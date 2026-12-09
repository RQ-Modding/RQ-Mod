/* Copyright (C) 2026 Rance Quest modding fork
 *
 * rq.chara roster API: define (create) and recruit (provide) characters,
 * edit existing ones, observe skill removal, plus rq.store (per-save state).
 *
 * C adds three small hooks and no game logic:
 *   - tail of Ｃ生成／キャラデータ: builds a Lua-defined character per flag
 *     (基本, スキル, ステータス). Base-game numbers fall through untouched.
 *   - tail of Ｃ生成: runs on_create callbacks.
 *   - head of ＣＳ削除: runs on_forget callbacks (cost is still readable).
 * Edits are applied from the end of Ｃ再計算 (rq_roster_apply).
 */

#ifdef RQ_MODLOADER

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>

#include "lua.h"
#include "lauxlib.h"

#include "cJSON.h"
#include "system4.h"
#include "system4/ain.h"
#include "system4/buffer.h"
#include "system4/file.h"
#include "system4/instructions.h"
#include "system4/string.h"
#include "system4/utfsjis.h"

#include "xsystem4.h"
#include "modloader.h"
#include "modloader_priv.h"
#include "vm.h"
#include "vm/heap.h"
#include "vm/page.h"

/* 2.71.0: 1024 each (96 and 192 before), for a project with a hundred characters and more. */
#define TPL_MAX RQ_TPL_MAX
#define EDIT_MAX 1024
#define CB_MAX 16
#define ID_MAX 64
/* sＣ.台詞 is an array of 6 and the game uses 1 to 5 (キャラ_台詞確認): its own turn, another's turn,
 * a basic attack, a special attack, support. A sixth wrote 台詞[6], and the VM's bounds error closed
 * the game when the character was made (before 2.70.1). */
#define LINES_MAX 5
#define MOD_MAX 48
#define SKILL_SLOT_RANK 568

struct tpl {
	char id[ID_MAX];
	char mod[MOD_MAX];
	int no;
	int ref;
};

struct edit {
	char mod[MOD_MAX];
	int no;
	int ref;
};

static int g_on;
static struct tpl g_tpl[TPL_MAX];
static int g_ntpl;
static struct rq_numbers g_nums;
static struct edit g_edit[EDIT_MAX];
static int g_nedit;
static int g_create_cb[CB_MAX];
static int g_ncreate;
static int g_forget_cb[CB_MAX];
static int g_nforget;
static int g_in_apply;
static int g_lua_forget;
static int g_forget_back;  /* rq.chara.forget (2.51.0): the points its on_forget callbacks gave */
static int g_forget_quiet; /* priv.forget_quiet (2.45.0): the loader tries the game's code */

static int f_create = -1, f_cdata = -1, f_base = -1, f_findno = -1, f_del = -1;
static int f_pta_add = -1, f_pta_del = -1, f_state = -1, f_name = -1, f_short = -1;
static int f_facestr = -1, f_line = -1, f_cs_add = -1, f_cs_del = -1, f_cs_find = -1;
static int f_cs_cost = -1, f_cs_rank = -1, f_stype = -1, f_points = -1, f_fa = -1;
static int f_recalc = -1, f_supply = -1, f_list = -1;
static int gi_c = -2;

static const struct { const char *alias; const char *jp; } k_fields[] = {
	{ "no", "番号" }, { "state", "登録状態" }, { "guest", "ゲスト" },
	{ "locked", "削除禁止" }, { "face", "顔ＣＧ" }, { "portrait", "立ち絵ＣＧ" },
	{ "class", "職業" }, { "sex", "性別" }, { "level", "ＬＶ" },
	{ "level_max", "ＬＶ最大" }, { "exp", "ＥＸＰ" }, { "exp_max", "ＥＸＰ最大" },
	{ "rebirths", "転生回数" }, { "hp", "体力" }, { "hp_max", "体力最大" },
	{ "spd", "素早さ" }, { "atk", "攻撃力" }, { "def", "防御力" },
	{ "hit", "命中率" }, { "eva", "回避率" }, { "crit", "必殺率" },
	{ "impact", "衝撃率" }, { "resist", "耐性率" }, { "mag", "魔法力" },
	{ "mdef", "魔抵力" }, { "fire_res", "炎耐性" }, { "ice_res", "氷耐性" },
	{ "thunder_res", "雷耐性" }, { "light_res", "光耐性" }, { "dark_res", "闇耐性" },
	{ "weak_element", "弱点属性" }, { "weapon", "武器" }, { "armor", "防具" },
	{ "item", "持ち物" }, { "special", "オプション" }, { "skill_points", "スキルポイント" },
	{ "race", "種族" }, { "type", "タイプ" }, { "model", "ポリゴン" },
	{ "boss", "ボス" }, { "weakness_known", "弱点把握" },
	{ "status", "状態変化" }, { "guard", "守護率" }, { "stealth", "隠密率" },
	{ "berserk", "狂戦士" }, { "bless_all", "全体加護" }, { "barrier", "バリア" },
	{ "atk_buff", "攻撃付与" }, { "def_buff", "防御付与" }, { "charge", "溜め" },
	{ "init_hp", "初期／体力最大" }, { "init_spd", "初期／素早さ" },
	{ "init_atk", "初期／攻撃力" }, { "init_def", "初期／防御力" },
	{ "init_hit", "初期／命中率" }, { "init_eva", "初期／回避率" },
	{ "init_crit", "初期／必殺率" }, { "init_impact", "初期／衝撃率" },
	{ "init_resist", "初期／耐性率" }, { "init_mag", "初期／魔法力" },
	{ "init_mdef", "初期／魔抵力" }, { "init_sp", "初期／スキルポイント" },
};
#define NFIELDS ((int)(sizeof k_fields / sizeof k_fields[0]))

/* ---- bytecode wrappers (same shape as modloader_chara.c / modloader_skill.c) ---- */

static void emit0(struct buffer *out, enum opcode op)
{
	buffer_write_int16(out, (uint16_t)op);
}

static void emit1(struct buffer *out, enum opcode op, int32_t arg)
{
	buffer_write_int16(out, (uint16_t)op);
	buffer_write_int32(out, (uint32_t)arg);
}

static void commit_wrap(struct ain *a, int fno, struct buffer *out)
{
	a->functions[fno].address = (uint32_t)(a->code_size + 6);
	a->code = xrealloc(a->code, a->code_size + out->index);
	memcpy(a->code + a->code_size, out->buf, out->index);
	a->code_size += out->index;
}

static int find_fn(struct ain *a, const char *utf8)
{
	char *sjis = rq_utf2sjis(utf8, 0);
	int fno;
	if (!sjis)
		return -1;
	fno = ain_get_function(a, sjis);
	free(sjis);
	return fno;
}

/* Call the original, then CALLSYS. The original's return value stays on the stack. */
static int wrap_tail(struct ain *a, int fno, int sys, const char *tag)
{
	int dup = ain_dup_function(a, fno);
	int nargs = a->functions[fno].nr_args;
	int i;
	struct buffer out;

	buffer_init(&out, NULL, 0);
	emit1(&out, FUNC, fno);
	if (fno == f_cdata) {
		/* A custom number is not in the game's list. Without this the search ends in a TADA error line. */
		emit1(&out, CALLSYS, VM_XSYS_ROSTER_CUSTOM);
		emit1(&out, IFZ, (int32_t)(a->code_size + 6 + 6 + 6 + 6 + 6 + 2));
		emit1(&out, PUSH, 0);
		emit1(&out, CALLSYS, sys);
		emit0(&out, RETURN);
	}
	for (i = 0; i < nargs; i++) {
		emit1(&out, SH_LOCALREF, i);
		if (a->functions[fno].vars[i].type.data == AIN_STRING) {
			emit0(&out, DUP);
			emit0(&out, SP_INC);
		}
	}
	emit1(&out, CALLFUNC, dup);
	emit1(&out, CALLSYS, sys);
	emit0(&out, RETURN);
	emit1(&out, ENDFUNC, fno);
	commit_wrap(a, fno, &out);
	rq_log("roster: %s", tag);
	return 1;
}

/* CALLSYS first (it pops the two int args and pushes them back), then the original. */
static int wrap_head2(struct ain *a, int fno, int sys, const char *tag)
{
	int dup = ain_dup_function(a, fno);
	struct buffer out;

	buffer_init(&out, NULL, 0);
	emit1(&out, FUNC, fno);
	emit1(&out, SH_LOCALREF, 0);
	emit1(&out, SH_LOCALREF, 1);
	emit1(&out, CALLSYS, sys);
	emit1(&out, CALLFUNC, dup);
	emit0(&out, RETURN);
	emit1(&out, ENDFUNC, fno);
	commit_wrap(a, fno, &out);
	rq_log("roster: %s", tag);
	return 1;
}

/* ---- AIN calls ---- */

static int ci(int fno, int n, ...)
{
	va_list ap;
	int i;

	if (fno < 0)
		return 0;
	va_start(ap, n);
	for (i = 0; i < n; i++) {
		int v = va_arg(ap, int);
		stack_push(v);
	}
	va_end(ap);
	vm_call(fno, -1);
	if (ain->functions[fno].return_type.data == AIN_VOID)
		return 0;
	return stack_pop().i;
}

static int new_str(const char *utf)
{
	char *sj = rq_utf2sjis(utf ? utf : "", 0);
	struct string *s;
	int slot;

	if (!sj)
		sj = strdup("");
	s = make_string(sj, strlen(sj));
	free(sj);
	if (!s)
		return vm_string_ref(string_ref(&EMPTY_STRING));
	slot = heap_alloc_slot(VM_STRING);
	heap[slot].s = s;
	return slot;
}

static void drop_ret(int fno)
{
	int ret;
	if (ain->functions[fno].return_type.data == AIN_VOID)
		return;
	ret = stack_pop().i;
	if (ain->functions[fno].return_type.data == AIN_STRING)
		heap_unref(ret);
}

/* fn(i0, [i1,] "text"): setters that read when the text is empty. */
static void call_text(int fno, int nint, int a, int b, const char *utf)
{
	if (fno < 0 || !utf || !utf[0])
		return;
	if (nint >= 1)
		stack_push(a);
	if (nint >= 2)
		stack_push(b);
	stack_push(new_str(utf));
	vm_call(fno, -1);
	drop_ret(fno);
}

static char *local_utf(int idx)
{
	struct string *s = heap_get_string(local_get(idx).i);
	char *u;
	if (!s)
		return strdup("");
	u = rq_sjis2utf(s->text, 0);
	return u ? u : strdup("");
}

/* ---- direct access to Ｃ[iic] ---- */

static struct page *slot_page(int slot)
{
	if (!page_index_valid(slot))
		return NULL;
	return heap_get_page(slot);
}

static struct page *cpage(int iic);

/* A number past Ｃ is a fatal VM error in the game's getters, so calls check it first. */
int rq_chara_exists(int iic)
{
	return cpage(iic) != NULL;
}

static struct page *cpage(int iic)
{
	struct page *arr;
	if (gi_c == -2) {
		char *sj = rq_utf2sjis("Ｃ", 0);
		gi_c = sj ? ain_get_global(ain, sj) : -1;
		free(sj);
	}
	if (!ain || gi_c < 0 || gi_c >= ain->nr_globals || !heap || !heap_size || !heap[0].page)
		return NULL;
	arr = slot_page(global_get(gi_c).i);
	if (!arr || arr->type != ARRAY_PAGE || iic <= 0 || iic >= arr->nr_vars)
		return NULL;
	return slot_page(arr->values[iic].i);
}

static int memb_utf(struct page *p, const char *utf)
{
	struct ain_struct *s;
	char *sj;
	int i, m = -1;

	if (!p || p->type != STRUCT_PAGE || !ain || p->index < 0 || p->index >= ain->nr_structures)
		return -1;
	sj = rq_utf2sjis(utf, 0);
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

/* One int member of a character by its Japanese name, or fallback. */
int rq_chara_member(int iic, const char *utf, int fallback)
{
	struct page *p = cpage(iic);
	int m = memb_utf(p, utf);

	return m < 0 ? fallback : p->values[m].i;
}

/* HP and its most, read every frame in a fight, so the members are looked up once. */
int rq_chara_hp(int iic, int *hp, int *max)
{
	static int st = -1, m_hp = -1, m_max = -1;
	struct page *p = cpage(iic);

	if (!p)
		return 0;
	if (p->index != st) {
		st = p->index;
		m_hp = memb_utf(p, "体力");
		m_max = memb_utf(p, "体力最大");
	}
	if (m_hp < 0 || m_max < 0)
		return 0;
	*hp = p->values[m_hp].i;
	*max = p->values[m_max].i;
	return 1;
}

static const char *alias_jp(const char *alias)
{
	int i;
	for (i = 0; i < NFIELDS; i++) {
		if (!strcmp(k_fields[i].alias, alias))
			return k_fields[i].jp;
	}
	return NULL;
}

static int mread(struct page *p, const char *jp, int *out)
{
	int m = memb_utf(p, jp);
	if (m < 0)
		return 0;
	*out = p->values[m].i;
	return 1;
}

static int mwrite(struct page *p, const char *jp, int v)
{
	int m = memb_utf(p, jp);
	if (m < 0)
		return 0;
	page_set_var(p, m, v);
	return 1;
}

static char *mstr(struct page *p, const char *jp)
{
	int m = memb_utf(p, jp);
	struct string *s;
	char *u;

	if (m < 0 || !string_index_valid(p->values[m].i))
		return strdup("");
	s = heap_get_string(p->values[m].i);
	if (!s || s->size <= 0)
		return strdup("");
	u = rq_sjis2utf(s->text, (size_t)s->size);
	return u ? u : strdup("");
}

static int chara_no(int iic)
{
	int v = 0;
	struct page *p = cpage(iic);
	if (p)
		mread(p, "番号", &v);
	return v;
}

/* ---- ids ---- */

static struct tpl *tpl_by_no(int no)
{
	int i = rq_numbers_by_no(&g_nums, no);
	return i >= 0 ? &g_tpl[i] : NULL;
}

static const char *tpl_id_at(int i)
{
	return g_tpl[i].id;
}

static struct tpl *tpl_by_id(const char *id)
{
	int i = rq_numbers_by_id(&g_nums, id, tpl_id_at);
	return i >= 0 ? &g_tpl[i] : NULL;
}

/* A text id's number: its template's (the mod's `no`, or the hash), else the hash, so a character
 * whose mod is gone is still found by its id in a save (2.71.0; the hash alone before). */
static int id_to_no(const char *id)
{
	struct tpl *t = tpl_by_id(id);
	return t ? t->no : rq_id_hash_no(id);
}

/* The loader's own Lua that keeps values for a mod (rq.config.settings, 2.35.0) runs from its own
 * frames, where no mod is on the stack; as_mod sets the mod those calls are filed under. */
static char g_as_mod[128];

static const char *mod_of(lua_State *L)
{
	const char *m;
	if (g_as_mod[0])
		return g_as_mod;
	m = rq_lua_caller_mod(L);
	return m && m[0] ? m : "_";
}

/* as_mod(id, fn, ...): fn(...) with rq.store, rq.store.global and rq.savedata keyed by mod id.
 * Given only to the loader's own Lua parts, never to a mod. */
int rq_lua_as_mod(lua_State *L)
{
	char saved[sizeof g_as_mod];
	const char *id = luaL_checkstring(L, 1);
	int status;

	luaL_checktype(L, 2, LUA_TFUNCTION);
	memcpy(saved, g_as_mod, sizeof saved);
	snprintf(g_as_mod, sizeof g_as_mod, "%s", id);
	status = lua_pcall(L, lua_gettop(L) - 2, LUA_MULTRET, 0);
	memcpy(g_as_mod, saved, sizeof saved);
	if (status != LUA_OK)
		return lua_error(L);
	return lua_gettop(L) - 1;
}

/* Number or text id at stack index idx. */
static int resolve_no(lua_State *L, int idx)
{
	if (lua_type(L, idx) == LUA_TNUMBER)
		return (int)lua_tointeger(L, idx);
	if (lua_type(L, idx) == LUA_TSTRING)
		return id_to_no(lua_tostring(L, idx));
	return luaL_error(L, "character must be a number or a text id");
}

static int ensure(lua_State *L)
{
	if (!ain)
		return luaL_error(L, "AIN not loaded");
	if (!rq_roster_install(ain))
		return luaL_error(L, "roster install failed (see logs/rqmod.log)");
	return 0;
}

/* ---- Lua table helpers (t is an absolute index) ---- */

static int tint(lua_State *L, int t, const char *key, int def)
{
	int v = def;
	lua_getfield(L, t, key);
	if (lua_isnumber(L, -1))
		v = (int)lua_tointeger(L, -1);
	else if (lua_isboolean(L, -1))
		v = lua_toboolean(L, -1);
	lua_pop(L, 1);
	return v;
}

static char *tstr(lua_State *L, int t, const char *key)
{
	char *out = NULL;
	lua_getfield(L, t, key);
	if (lua_isstring(L, -1))
		out = strdup(lua_tostring(L, -1));
	lua_pop(L, 1);
	return out;
}

/* ---- field writes shared by define and edit ---- */

static int set_slots(int iic, int n)
{
	int want = n - 2, row, cur, changed = 0;

	if (want < 1)
		want = 1;
	row = ci(f_cs_find, 3, iic, SKILL_SLOT_RANK, 0);
	if (!row) {
		ci(f_cs_add, 3, iic, SKILL_SLOT_RANK, want);
		row = ci(f_cs_find, 3, iic, SKILL_SLOT_RANK, 0);
		changed = 1;
	}
	if (row) {
		cur = ci(f_cs_rank, 3, iic, row, -1);
		if (cur != want) {
			ci(f_cs_rank, 3, iic, row, want);
			changed = 1;
		}
	}
	if (ci(f_fa, 3, iic, 3, -1) != want) {
		ci(f_fa, 3, iic, 3, want);
		changed = 1;
	}
	return changed;
}

/* Returns 1 if a value changed, 0 if not, -1 for an unknown key. Value at vidx. */
static int set_alias(lua_State *L, int iic, struct page *p, const char *key, int vidx)
{
	const char *jp;
	int cur, v;

	if (!strcmp(key, "name") || !strcmp(key, "short") || !strcmp(key, "face_name")) {
		const char *s = lua_tostring(L, vidx);
		char *now;
		int changed;
		if (!s || !s[0])
			return 0;
		now = mstr(p, !strcmp(key, "name") ? "名前" : !strcmp(key, "short") ? "短縮名前" : "顔ＣＧ文字列");
		changed = strcmp(now, s) != 0;
		free(now);
		if (changed)
			call_text(!strcmp(key, "name") ? f_name : !strcmp(key, "short") ? f_short : f_facestr,
				  1, iic, 0, s);
		return changed;
	}
	if (!strcmp(key, "slots"))
		return set_slots(iic, (int)lua_tointeger(L, vidx));
	jp = alias_jp(key);
	if (!jp)
		return -1;
	if (lua_isboolean(L, vidx))
		v = lua_toboolean(L, vidx);
	else
		v = (int)lua_tointeger(L, vidx);
	if (!mread(p, jp, &cur))
		return -1;
	if (cur == v)
		return 0;
	/* A mod image on a character that already shows a game CG: replace that CG instead
	 * (the screens built at load keep the number they read). */
	if ((!strcmp(key, "face") || !strcmp(key, "portrait")) && v >= 900000 && cur > 0 && cur < 900000) {
		rq_image_redirect(cur, v);
		return 0;
	}
	mwrite(p, jp, v);
	return 1;
}

static int apply_init(lua_State *L, int iic, struct page *p, int t)
{
	int changed = 0;
	lua_pushnil(L);
	while (lua_next(L, t)) {
		if (lua_type(L, -2) == LUA_TSTRING && lua_isnumber(L, -1)) {
			char key[48];
			int r;
			snprintf(key, sizeof key, "init_%s", lua_tostring(L, -2));
			r = set_alias(L, iic, p, key, lua_gettop(L));
			if (r > 0)
				changed = 1;
			else if (r < 0)
				rq_log("roster: unknown init stat '%s'", lua_tostring(L, -2));
		}
		lua_pop(L, 1);
	}
	return changed;
}

/* A skill row's cost field (Ｃ[iic].スキル[row].コスト), which the game writes only as 0 and never
 * reads: the loader keeps the purchase record there (2.45.0, lua/skills.lua), -1 for "given". */
static void mark_given(int iic, int id)
{
	struct page *p = cpage(iic), *arr, *rowp;
	int row = ci(f_cs_find, 3, iic, id, 0);
	int mi;

	if (!p || row <= 0 || ci(f_cs_cost, 3, iic, row, -1) != 0)
		return;
	mi = memb_utf(p, "スキル");
	if (mi < 0)
		return;
	arr = slot_page(p->values[mi].i);
	if (!arr || row >= arr->nr_vars)
		return;
	rowp = slot_page(arr->values[row].i);
	if (rowp)
		mwrite(rowp, "コスト", -1);
}

/* Learn skills from { {id=, n=}, ... }. Idempotent: use-count skills are never stacked twice.
 * mark: an edit's grant, marked "given" in the row's cost field (2.45.0). */
static int apply_learn(lua_State *L, int iic, int t, int mark)
{
	int i, n = (int)lua_rawlen(L, t), changed = 0;

	for (i = 1; i <= n; i++) {
		int id, cnt, row;
		lua_rawgeti(L, t, i);
		if (!lua_istable(L, -1)) {
			lua_pop(L, 1);
			continue;
		}
		id = tint(L, lua_gettop(L), "id", 0);
		cnt = tint(L, lua_gettop(L), "n", 1);
		lua_pop(L, 1);
		if (id <= 0)
			continue;
		row = ci(f_cs_find, 3, iic, id, 0);
		if (!row) {
			ci(f_cs_add, 3, iic, id, cnt);
			changed = 1;
			if (mark)
				mark_given(iic, id);
		} else {
			int type = ci(f_stype, 2, id, -1);
			if ((type == 20 || type == 30) && ci(f_cs_rank, 3, iic, row, -1) < cnt) {
				ci(f_cs_add, 3, iic, id, cnt);
				changed = 1;
				if (mark)
					mark_given(iic, id);
			}
		}
	}
	return changed;
}

/* ---- creating a Lua-defined character (one call per flag) ---- */

static void build_base(lua_State *L, int t, int iic, int no)
{
	char *name = tstr(L, t, "name");
	char *shortn = tstr(L, t, "short");
	char *facestr = tstr(L, t, "face_name");
	int face = tint(L, t, "face", 2916);
	int job = tint(L, t, "class", 1);
	int level = tint(L, t, "level", 1);
	int level_max = tint(L, t, "level_max", 35);
	int slots = tint(L, t, "slots", 3);
	struct page *p;
	int i, n;

	stack_push(iic);
	stack_push(no);
	stack_push(vm_string_ref(string_ref(&EMPTY_STRING)));
	stack_push(face);
	stack_push(job);
	stack_push(level);
	stack_push(level_max);
	stack_push(slots);
	stack_push(0);
	vm_call(f_base, -1);
	drop_ret(f_base);

	call_text(f_name, 1, iic, 0, name);
	call_text(f_short, 1, iic, 0, shortn ? shortn : name);
	call_text(f_facestr, 1, iic, 0, facestr);
	free(name);
	free(shortn);
	free(facestr);

	p = cpage(iic);
	if (p) {
		mwrite(p, "性別", tint(L, t, "sex", 2));
		lua_pushnil(L);
		while (lua_next(L, t)) {
			if (lua_type(L, -2) == LUA_TSTRING) {
				const char *k = lua_tostring(L, -2);
				if (alias_jp(k) && strcmp(k, "no") && strcmp(k, "face") && strcmp(k, "class")
				    && strcmp(k, "level") && strcmp(k, "level_max") && strcmp(k, "sex")
				    && strncmp(k, "init_", 5) && !rq_item_is_gear_key(k))
					set_alias(L, iic, p, k, lua_gettop(L));
			}
			lua_pop(L, 1);
		}
	}

	lua_getfield(L, t, "lines");
	if (lua_istable(L, -1)) {
		n = (int)lua_rawlen(L, -1);
		for (i = 1; i <= n && i <= LINES_MAX; i++) {
			lua_rawgeti(L, -1, i);
			if (lua_isstring(L, -1))
				call_text(f_line, 2, iic, i, lua_tostring(L, -1));
			lua_pop(L, 1);
		}
	}
	lua_pop(L, 1);
}

static void apply_template(lua_State *L, struct tpl *t, int iic, int no, const char *flag)
{
	int tab;
	struct page *p;

	if (!L)
		return;
	lua_rawgeti(L, LUA_REGISTRYINDEX, t->ref);
	tab = lua_gettop(L);
	if (!lua_istable(L, tab)) {
		lua_pop(L, 1);
		return;
	}
	if (!strcmp(flag, "基本")) {
		build_base(L, tab, iic, no);
	} else if (!strcmp(flag, "スキル")) {
		lua_getfield(L, tab, "skills");
		if (lua_istable(L, -1))
			apply_learn(L, iic, lua_gettop(L), 0);
		lua_pop(L, 1);
	} else if (!strcmp(flag, "ステータス")) {
		p = cpage(iic);
		lua_getfield(L, tab, "init");
		if (p && lua_istable(L, -1))
			apply_init(L, iic, p, lua_gettop(L));
		lua_pop(L, 1);
	}
	lua_pop(L, 1);
}

static void apply_edit_inits(lua_State *L, int iic, int no)
{
	struct page *p = cpage(iic);
	int i;

	if (!L || !p)
		return;
	for (i = 0; i < g_nedit; i++) {
		if (g_edit[i].no != no)
			continue;
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_edit[i].ref);
		if (lua_istable(L, -1)) {
			lua_getfield(L, -1, "init");
			if (lua_istable(L, -1))
				apply_init(L, iic, p, lua_gettop(L));
			lua_pop(L, 1);
		}
		lua_pop(L, 1);
	}
}

/* ---- syscalls ---- */

static void roster_data(void)
{
	int ret = stack_pop().i;
	int iic = local_get(0).i;
	int no = local_get(1).i;
	struct tpl *t;

	if (no == 0 && iic > 0)
		no = chara_no(iic);
	t = tpl_by_no(no);
	if (iic > 0 && (t || g_nedit > 0)) {
		char *flag = local_utf(2);
		if (t) {
			apply_template(rq_lua(), t, iic, no, flag);
			ret = 1;
		}
		/* Ｃ再計算 re-runs this flag to reset the 初期／* bonuses, so edits must write
		 * them here, before the stats are computed. */
		if (!strcmp(flag, "ステータス"))
			apply_edit_inits(rq_lua(), iic, no);
		free(flag);
	}
	stack_push(ret);
}

static void call_cb_list(lua_State *L, const int *refs, int n, int iic, int no)
{
	int i;
	struct tpl *t = tpl_by_no(no);

	for (i = 0; i < n; i++) {
		lua_rawgeti(L, LUA_REGISTRYINDEX, refs[i]);
		lua_newtable(L);
		lua_pushinteger(L, iic);
		lua_setfield(L, -2, "iic");
		lua_pushinteger(L, no);
		lua_setfield(L, -2, "no");
		if (t) {
			lua_pushstring(L, t->id);
			lua_setfield(L, -2, "id");
		}
		if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
			rq_log("chara on_create error: %s", lua_tostring(L, -1));
			lua_pop(L, 1);
		}
	}
}

static void roster_create(void)
{
	int iic = stack_pop().i;
	int no = local_get(0).i;
	lua_State *L = rq_lua();

	if (iic > 0 && L) {
		struct tpl *t = tpl_by_no(no);
		int ran = 0, i;
		if (t) {
			lua_rawgeti(L, LUA_REGISTRYINDEX, t->ref);
			rq_item_give_gear(L, lua_gettop(L), iic);
			lua_pop(L, 1);
			ran = 1;
		}
		for (i = 0; i < g_nedit; i++) {
			if (g_edit[i].no != no)
				continue;
			lua_rawgeti(L, LUA_REGISTRYINDEX, g_edit[i].ref);
			if (lua_istable(L, -1))
				rq_item_give_gear(L, lua_gettop(L), iic);
			lua_pop(L, 1);
			ran = 1;
		}
		if (t) {
			lua_rawgeti(L, LUA_REGISTRYINDEX, t->ref);
			lua_getfield(L, -1, "on_create");
			if (lua_isfunction(L, -1)) {
				lua_pushinteger(L, iic);
				if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
					rq_log("roster: on_create error: %s", lua_tostring(L, -1));
					lua_pop(L, 1);
				}
				ran = 1;
			} else {
				lua_pop(L, 1);
			}
			lua_pop(L, 1);
		}
		if (g_ncreate > 0) {
			call_cb_list(L, g_create_cb, g_ncreate, iic, no);
			ran = 1;
		}
		if (ran) {
			ci(f_recalc, 1, iic);
			ci(f_supply, 1, iic);
		}
	}
	stack_push(iic);
}

static void roster_forget(void)
{
	int iis = stack_pop().i;
	int iic = stack_pop().i;
	lua_State *L = rq_lua();

	if (L && g_nforget > 0 && !g_forget_quiet && iic > 0 && iis > 0) {
		int row = ci(f_cs_find, 3, iic, iis, 0);
		if (row) {
			int cost = ci(f_cs_cost, 3, iic, row, -1);
			int rank = ci(f_cs_rank, 3, iic, row, -1);
			int total = 0, i, fno;
			char *caller = NULL;

			if (g_lua_forget) {
				caller = strdup("lua");
			} else {
				fno = vm_call_stack_fno(1);
				if (fno >= 0 && fno < ain->nr_functions)
					caller = rq_sjis2utf(ain->functions[fno].name, 0);
			}
			for (i = 0; i < g_nforget; i++) {
				lua_rawgeti(L, LUA_REGISTRYINDEX, g_forget_cb[i]);
				lua_newtable(L);
				lua_pushinteger(L, iic);
				lua_setfield(L, -2, "iic");
				lua_pushinteger(L, iis);
				lua_setfield(L, -2, "skill");
				lua_pushinteger(L, row);
				lua_setfield(L, -2, "slot");
				lua_pushinteger(L, rank);
				lua_setfield(L, -2, "rank");
				lua_pushinteger(L, cost);
				lua_setfield(L, -2, "cost");
				lua_pushstring(L, caller ? caller : "");
				lua_setfield(L, -2, "caller");
				if (lua_pcall(L, 1, 1, 0) != LUA_OK) {
					rq_log("chara on_forget error: %s", lua_tostring(L, -1));
				} else if (lua_isnumber(L, -1) && lua_tointeger(L, -1) > 0) {
					total += (int)lua_tointeger(L, -1);
				}
				lua_pop(L, 1);
			}
			free(caller);
			if (total > 0)
				ci(f_points, 2, iic, ci(f_points, 2, iic, -1) + total);
			if (g_lua_forget)
				g_forget_back += total;
		}
	}
	stack_push(iic);
	stack_push(iis);
}

int rq_roster_syscall(int code)
{
	switch ((enum vm_extra_syscall)code) {
	case VM_XSYS_ROSTER_DATA:
		roster_data();
		return 1;
	case VM_XSYS_ROSTER_CUSTOM: {
		int no = local_get(1).i;
		if (no == 0 && local_get(0).i > 0)
			no = chara_no(local_get(0).i);
		stack_push(no >= 1000 ? 1 : 0);
		return 1;
	}
	case VM_XSYS_ROSTER_CREATE:
		roster_create();
		return 1;
	case VM_XSYS_ROSTER_FORGET:
		roster_forget();
		return 1;
	default:
		return 0;
	}
}

/* ---- edits: re-applied from the end of Ｃ再計算 ---- */

void rq_roster_apply(int iic)
{
	lua_State *L = rq_lua();
	struct page *p;
	int i, no, state, changed = 0;

	if (!g_on || g_in_apply || g_nedit == 0 || !L)
		return;
	p = cpage(iic);
	if (!p || !mread(p, "登録状態", &state) || state == 0 || !mread(p, "番号", &no))
		return;
	for (i = 0; i < g_nedit; i++) {
		int tab;
		if (g_edit[i].no != no)
			continue;
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_edit[i].ref);
		tab = lua_gettop(L);
		if (lua_istable(L, tab)) {
			lua_pushnil(L);
			while (lua_next(L, tab)) {
				if (lua_type(L, -2) == LUA_TSTRING) {
					const char *k = lua_tostring(L, -2);
					int r = 0;
					if (!strcmp(k, "learn")) {
						if (lua_istable(L, -1))
							r = apply_learn(L, iic, lua_gettop(L), 1);
					} else if (!strcmp(k, "init")) {
						r = 0; /* written during the ステータス flag of Ｃ再計算 */
					} else if (rq_item_is_gear_key(k)) {
						r = 0; /* given once, when the character is created */
					} else if (!strcmp(k, "on_recalc")) {
						if (lua_isfunction(L, -1)) {
							lua_pushvalue(L, -1);
							lua_pushinteger(L, iic);
							if (lua_pcall(L, 1, 1, 0) != LUA_OK) {
								rq_log("roster: edit on_recalc error: %s", lua_tostring(L, -1));
							} else if (lua_toboolean(L, -1)) {
								r = 1;
							}
							lua_pop(L, 1);
						}
					} else {
						r = set_alias(L, iic, p, k, lua_gettop(L));
						if (r < 0) {
							rq_log("roster: edit key '%s' unknown", k);
							r = 0;
						}
					}
					if (r > 0)
						changed = 1;
				}
				lua_pop(L, 1);
			}
		}
		lua_pop(L, 1);
	}
	if (changed) {
		g_in_apply = 1;
		ci(f_recalc, 1, iic);
		g_in_apply = 0;
	}
}

/* A load brings back characters as they were saved, and the game may not recalculate
 * them for a long time (opening the party screen does not), so on the next frame every
 * edited character is recalculated once, which applies the edits. */
static int g_stale;

void rq_roster_mark_stale(void)
{
	g_stale = 1;
}

void rq_roster_refresh(void)
{
	int iic, i, no, state, count = 0;

	if (!g_stale)
		return;
	g_stale = 0;
	if (!g_on || g_nedit == 0 || f_recalc < 0 || !rq_lua())
		return;
	for (iic = 1; iic < 1000; iic++) {
		struct page *p = cpage(iic);
		int hit = 0;
		if (!p || !mread(p, "登録状態", &state) || state == 0 || !mread(p, "番号", &no))
			continue;
		for (i = 0; i < g_nedit && !hit; i++)
			hit = g_edit[i].no == no;
		if (!hit)
			continue;
		ci(f_recalc, 1, iic);
		count++;
	}
	if (count)
		rq_log("roster: edits applied to %d existing characters", count);
}

/* ---- install ---- */

int rq_roster_install(struct ain *a)
{
	if (g_on)
		return 1;
	if (!a)
		return 0;

	f_create = find_fn(a, "Ｃ生成");
	f_cdata = find_fn(a, "Ｃ生成／キャラデータ");
	f_base = find_fn(a, "Ｃ生成／基本データ");
	f_findno = find_fn(a, "Ｃ番号取得");
	f_del = find_fn(a, "Ｃ削除");
	f_pta_add = find_fn(a, "ＰＴＡ登録");
	f_pta_del = find_fn(a, "ＰＴＡ解除");
	f_state = find_fn(a, "Ｃ登録状態");
	f_name = find_fn(a, "Ｃ名前");
	f_short = find_fn(a, "Ｃ短縮名前");
	f_facestr = find_fn(a, "Ｃ顔ＣＧ文字列");
	f_line = find_fn(a, "Ｃ台詞");
	f_cs_add = find_fn(a, "ＣＳ追加");
	f_cs_del = find_fn(a, "ＣＳ削除");
	f_cs_find = find_fn(a, "ＣＳ番号取得");
	f_cs_cost = find_fn(a, "ＣＳコスト");
	f_cs_rank = find_fn(a, "ＣＳランク");
	f_stype = find_fn(a, "Ｓタイプ");
	f_points = find_fn(a, "Ｃスキルポイント");
	f_fa = find_fn(a, "ＣＦＡ");
	f_recalc = find_fn(a, "Ｃ再計算");
	f_supply = find_fn(a, "Ｃ補給");
	f_list = find_fn(a, "キャラデータ一覧_更新"); /* the Party tab's character list; optional */

	if (f_create < 0 || f_cdata < 0 || f_base < 0 || f_findno < 0 || f_del < 0
	    || f_pta_add < 0 || f_pta_del < 0 || f_state < 0 || f_name < 0 || f_short < 0
	    || f_facestr < 0 || f_line < 0 || f_cs_add < 0 || f_cs_del < 0 || f_cs_find < 0
	    || f_cs_cost < 0 || f_cs_rank < 0 || f_stype < 0 || f_points < 0 || f_fa < 0
	    || f_recalc < 0 || f_supply < 0) {
		rq_log("roster: missing AIN symbol (create=%d cdata=%d base=%d del=%d cs_cost=%d points=%d)",
		       f_create, f_cdata, f_base, f_del, f_cs_cost, f_points);
		return 0;
	}
	if (!rq_chara_install(a))
		return 0;
	if (!wrap_tail(a, f_cdata, VM_XSYS_ROSTER_DATA, "Ｃ生成／キャラデータ tail -> template"))
		return 0;
	if (!wrap_tail(a, f_create, VM_XSYS_ROSTER_CREATE, "Ｃ生成 tail -> on_create"))
		return 0;
	if (!wrap_head2(a, f_cs_del, VM_XSYS_ROSTER_FORGET, "ＣＳ削除 head -> on_forget"))
		return 0;
	g_on = 1;
	return 1;
}

/* ---- Lua: define / recruit / lookup ---- */

/* The define's `no` (2.71.0): 0 when it has none, -1 when it is not a whole number from 1000 to
 * 9999. */
static int def_no(lua_State *L)
{
	int isint = 0;
	lua_Integer v;

	lua_getfield(L, 1, "no");
	if (lua_isnil(L, -1)) {
		lua_pop(L, 1);
		return 0;
	}
	v = lua_type(L, -1) == LUA_TNUMBER ? lua_tointegerx(L, -1, &isint) : 0;
	lua_pop(L, 1);
	if (!isint || v < RQ_NO_MIN || v > RQ_NO_MAX)
		return -1;
	return (int)v;
}

int rq_lua_chara_define(lua_State *L)
{
	char *id;
	struct tpl *t, *other;
	int no;

	luaL_checktype(L, 1, LUA_TTABLE);
	rq_image_resolve_fields(L, 1);
	rq_item_check_gear(L, 1);
	ensure(L);
	lua_getfield(L, 1, "id");
	if (!lua_isstring(L, -1) || !lua_tostring(L, -1)[0])
		return luaL_error(L, "chara.define needs a text id");
	lua_pop(L, 1);
	lua_getfield(L, 1, "lines");
	if (!lua_isnil(L, -1) && (!lua_istable(L, -1) || lua_rawlen(L, -1) > LINES_MAX))
		return luaL_error(L, "chara.define: lines is a list of at most %d (its own turn, another's turn, "
		                  "a basic attack, a special attack, support)", LINES_MAX);
	lua_pop(L, 1);
	lua_getfield(L, 1, "id");
	id = strdup(lua_tostring(L, -1));
	lua_pop(L, 1);
	if (strlen(id) >= ID_MAX) {
		free(id);
		return luaL_error(L, "chara.define id is too long (max %d)", ID_MAX - 1);
	}
	no = def_no(L);
	if (no < 0) {
		free(id);
		return luaL_error(L, "chara.define: no is a whole number from %d to %d", RQ_NO_MIN, RQ_NO_MAX);
	}
	if (!no)
		no = rq_id_hash_no(id);
	t = tpl_by_id(id);
	other = tpl_by_no(no);
	if (other && other != t) {
		lua_pushfstring(L, "chara.define: '%s' (mod %s) and '%s' (mod %s) have the same number %d; "
		                "give one a no of its own", id, mod_of(L), other->id, other->mod, no);
		free(id);
		return lua_error(L);
	}
	if (!t) {
		if (g_ntpl >= TPL_MAX) {
			free(id);
			return luaL_error(L, "chara.define: more than %d characters", TPL_MAX);
		}
		t = &g_tpl[g_ntpl];
		rq_numbers_add(&g_nums, g_ntpl, id, no);
		g_ntpl++;
	} else {
		luaL_unref(L, LUA_REGISTRYINDEX, t->ref);
		rq_numbers_move(&g_nums, (int)(t - g_tpl), t->no, no);
	}
	snprintf(t->id, sizeof t->id, "%s", id);
	snprintf(t->mod, sizeof t->mod, "%s", mod_of(L));
	t->no = no;
	lua_pushvalue(L, 1);
	t->ref = luaL_ref(L, LUA_REGISTRYINDEX);
	free(id);
	rq_log("roster: defined '%s' as no %d", t->id, no);
	lua_pushinteger(L, no);
	return 1;
}

int rq_lua_chara_find(lua_State *L)
{
	int no = resolve_no(L, 1);
	int iic;

	ensure(L);
	iic = ci(f_findno, 1, no);
	if (iic <= 0) {
		lua_pushnil(L);
		return 1;
	}
	lua_pushinteger(L, iic);
	return 1;
}

int rq_lua_chara_recalc(lua_State *L)
{
	int iic = (int)luaL_checkinteger(L, 1);

	ensure(L);
	if (!cpage(iic))
		return luaL_error(L, "chara.recalc: no character at %d", iic);
	ci(f_recalc, 1, iic);
	if (lua_toboolean(L, 2))
		ci(f_supply, 1, iic);
	return 0;
}

int rq_lua_chara_is_recruited(lua_State *L)
{
	int no = resolve_no(L, 1);
	ensure(L);
	lua_pushboolean(L, ci(f_findno, 1, no) > 0);
	return 1;
}

int rq_lua_chara_recruit(lua_State *L)
{
	int no = resolve_no(L, 1);
	int iic;

	ensure(L);
	if (no >= 1000 && !tpl_by_no(no))
		return luaL_error(L, "unknown character: define it before recruiting");
	iic = ci(f_findno, 1, no);
	if (iic <= 0) {
		iic = ci(f_create, 1, no);
		if (iic <= 0) {
			lua_pushnil(L);
			lua_pushstring(L, "the game refused to create it (roster full or bad number)");
			return 2;
		}
	}
	if (lua_istable(L, 2)) {
		int state = tint(L, 2, "state", 0);
		int party = tint(L, 2, "party", 0);
		if (state > 0)
			ci(f_state, 2, iic, state);
		if (party > 0)
			ci(f_pta_add, 2, iic, party);
	}
	ci(f_list, 0);
	lua_pushinteger(L, iic);
	return 1;
}

int rq_lua_chara_dismiss(lua_State *L)
{
	int iic = (int)luaL_checkinteger(L, 1);

	ensure(L);
	if (!cpage(iic) || iic < 20)
		return luaL_error(L, "dismiss: not a roster slot");
	ci(f_pta_del, 1, iic);
	ci(f_del, 1, iic);
	ci(f_list, 0);
	return 0;
}

int rq_lua_chara_number(lua_State *L)
{
	int iic = (int)luaL_checkinteger(L, 1);
	int no = chara_no(iic);
	if (no <= 0) {
		lua_pushnil(L);
		return 1;
	}
	lua_pushinteger(L, no);
	return 1;
}

/* rq.chara.no(id), 2.71.0: the number a defined character's id took. */
int rq_lua_chara_no(lua_State *L)
{
	struct tpl *t = tpl_by_id(luaL_checkstring(L, 1));
	if (!t) {
		lua_pushnil(L);
		return 1;
	}
	lua_pushinteger(L, t->no);
	return 1;
}

int rq_lua_chara_id_of(lua_State *L)
{
	struct tpl *t = tpl_by_no((int)luaL_checkinteger(L, 1));
	if (!t) {
		lua_pushnil(L);
		return 1;
	}
	lua_pushstring(L, t->id);
	return 1;
}

/* ---- Lua: edit ---- */

int rq_lua_chara_edit(lua_State *L)
{
	int no = resolve_no(L, 1);
	const char *mod = mod_of(L);
	int i;

	luaL_checktype(L, 2, LUA_TTABLE);
	rq_image_resolve_fields(L, 2);
	rq_item_check_gear(L, 2);
	ensure(L);
	for (i = 0; i < g_nedit; i++) {
		if (g_edit[i].no == no && !strcmp(g_edit[i].mod, mod)) {
			luaL_unref(L, LUA_REGISTRYINDEX, g_edit[i].ref);
			break;
		}
	}
	if (i == g_nedit) {
		if (g_nedit >= EDIT_MAX)
			return luaL_error(L, "chara.edit: more than %d patches", EDIT_MAX);
		g_nedit++;
	}
	g_edit[i].no = no;
	snprintf(g_edit[i].mod, sizeof g_edit[i].mod, "%s", mod);
	lua_pushvalue(L, 2);
	g_edit[i].ref = luaL_ref(L, LUA_REGISTRYINDEX);
	return 0;
}

/* ---- Lua: low level get/set ---- */

int rq_lua_chara_get(lua_State *L)
{
	int iic = (int)luaL_checkinteger(L, 1);
	struct page *p = cpage(iic);
	char *s;
	int i, v;
	struct tpl *t;

	if (!p) {
		lua_pushnil(L);
		return 1;
	}
	lua_newtable(L);
	lua_pushinteger(L, iic);
	lua_setfield(L, -2, "iic");
	for (i = 0; i < NFIELDS; i++) {
		if (mread(p, k_fields[i].jp, &v)) {
			if (!strcmp(k_fields[i].alias, "weakness_known"))
				lua_pushboolean(L, v != 0);
			else
				lua_pushinteger(L, v);
			lua_setfield(L, -2, k_fields[i].alias);
		}
	}
	s = mstr(p, "名前");
	lua_pushstring(L, s);
	lua_setfield(L, -2, "name");
	free(s);
	s = mstr(p, "短縮名前");
	lua_pushstring(L, s);
	lua_setfield(L, -2, "short");
	free(s);
	s = mstr(p, "顔ＣＧ文字列");
	lua_pushstring(L, s);
	lua_setfield(L, -2, "face_name");
	free(s);
	if (mread(p, "番号", &v) && (t = tpl_by_no(v)) != NULL) {
		lua_pushstring(L, t->id);
		lua_setfield(L, -2, "id");
	}
	/* 2.33.0: the game's own rule for the characters with no level cap (Rance, Reset Kalar,
	 * Dark Rance), by character number. */
	{
		static int f_uncapped = -2;
		if (f_uncapped == -2)
			f_uncapped = ain ? find_fn(ain, "キャラ_レベル上限なし") : -1;
		if (f_uncapped >= 0 && mread(p, "番号", &v)) {
			lua_pushboolean(L, ci(f_uncapped, 1, v) != 0);
			lua_setfield(L, -2, "uncapped");
		}
	}
	return 1;
}

int rq_lua_chara_set(lua_State *L)
{
	int iic = (int)luaL_checkinteger(L, 1);
	struct page *p = cpage(iic);

	luaL_checktype(L, 2, LUA_TTABLE);
	rq_image_resolve_fields(L, 2);
	ensure(L);
	if (!p)
		return luaL_error(L, "chara.set: no character at %d", iic);
	lua_pushnil(L);
	while (lua_next(L, 2)) {
		if (lua_type(L, -2) == LUA_TSTRING) {
			const char *k = lua_tostring(L, -2);
			if (set_alias(L, iic, p, k, lua_gettop(L)) < 0)
				return luaL_error(L, "chara.set: unknown field '%s'", k);
		}
		lua_pop(L, 1);
	}
	return 0;
}

int rq_lua_chara_skill_points(lua_State *L)
{
	int iic = (int)luaL_checkinteger(L, 1);
	ensure(L);
	lua_pushinteger(L, cpage(iic) ? ci(f_points, 2, iic, -1) : 0);
	return 1;
}

int rq_lua_chara_add_skill_points(lua_State *L)
{
	int iic = (int)luaL_checkinteger(L, 1);
	int delta = (int)luaL_checkinteger(L, 2);
	int now;

	if (!cpage(iic))
		return luaL_error(L, "no character at %d", iic);
	ensure(L);
	now = ci(f_points, 2, iic, -1) + delta;
	if (now < 0)
		now = 0;
	ci(f_points, 2, iic, now);
	lua_pushinteger(L, now);
	return 1;
}

int rq_lua_chara_forget(lua_State *L)
{
	int iic = (int)luaL_checkinteger(L, 1);
	int skill = (int)luaL_checkinteger(L, 2);
	int row, cost = 0;

	if (!cpage(iic))
		return luaL_error(L, "no character at %d", iic);
	ensure(L);
	row = ci(f_cs_find, 3, iic, skill, 0);
	if (!row) {
		lua_pushboolean(L, 0);
		return 1;
	}
	cost = ci(f_cs_cost, 3, iic, row, -1);
	g_forget_back = 0;
	g_lua_forget = 1;
	ci(f_cs_del, 2, iic, skill);
	g_lua_forget = 0;
	lua_pushboolean(L, 1);
	lua_pushinteger(L, cost);
	lua_pushinteger(L, g_forget_back);
	return 3;
}

static int add_cb(lua_State *L, int *refs, int *n)
{
	luaL_checktype(L, 1, LUA_TFUNCTION);
	ensure(L);
	if (*n >= CB_MAX)
		return luaL_error(L, "too many callbacks registered");
	lua_pushvalue(L, 1);
	refs[(*n)++] = luaL_ref(L, LUA_REGISTRYINDEX);
	return 0;
}

int rq_lua_chara_on_create(lua_State *L)
{
	return add_cb(L, g_create_cb, &g_ncreate);
}

int rq_lua_chara_on_forget(lua_State *L)
{
	return add_cb(L, g_forget_cb, &g_nforget);
}

/* priv.forget_quiet(on) (2.45.0): no on_forget while the loader tries the game's code on a
 * character inside priv.keep (Ｃ生成／キャラデータ removes skills, as Athena's 108). */
int rq_lua_forget_quiet(lua_State *L)
{
	g_forget_quiet = lua_toboolean(L, 1);
	return 0;
}

/* ---- rq.store: per-mod key/value, next to the active save ----
 * rq.store.global: the same calls, one file for every profile. */

struct store {
	cJSON *doc;
	int global;
	char path[RQ_PATH_MAX];
};

static struct store g_store_save, g_store_global = { .global = 1 };

static void store_open(struct store *st)
{
	FILE *f;
	long n;
	char *buf;
	const char *dir;

	if (st->doc)
		return;
	if (st->global) {
		dir = rq_saves_base_dir();
		if (!dir)
			dir = config.save_dir && config.save_dir[0] ? config.save_dir : g_rq_game_dir;
		snprintf(st->path, sizeof st->path, "%s\\rqmod-global.json", dir);
	} else {
		snprintf(st->path, sizeof st->path, "%s\\rqmod-store.json",
			 config.save_dir && config.save_dir[0] ? config.save_dir : g_rq_game_dir);
	}
	f = rq_fopen(st->path, "rb");
	if (f) {
		fseek(f, 0, SEEK_END);
		n = ftell(f);
		fseek(f, 0, SEEK_SET);
		if (n > 0 && n < (16 << 20) && (buf = malloc((size_t)n + 1)) != NULL) {
			if (fread(buf, 1, (size_t)n, f) == (size_t)n) {
				buf[n] = 0;
				st->doc = cJSON_Parse(buf);
			}
			free(buf);
		}
		fclose(f);
	}
	if (!st->doc || !cJSON_IsObject(st->doc)) {
		cJSON_Delete(st->doc);
		st->doc = cJSON_CreateObject();
	}
}

static void store_flush(struct store *st)
{
	FILE *f;
	char *s;

	if (!st->doc)
		return;
	s = cJSON_Print(st->doc);
	if (!s)
		return;
	f = rq_fopen(st->path, "wb");
	if (f) {
		fwrite(s, 1, strlen(s), f);
		fclose(f);
	} else {
		rq_log("store: cannot write %s", st->path);
	}
	free(s);
}

/* The global table's functions carry their store as an upvalue. */
static struct store *store_of(lua_State *L)
{
	struct store *st = lua_touserdata(L, lua_upvalueindex(1));
	return st ? st : &g_store_save;
}

static cJSON *store_mod(lua_State *L, struct store *st, int create)
{
	const char *mod = mod_of(L);
	cJSON *m;

	store_open(st);
	m = cJSON_GetObjectItemCaseSensitive(st->doc, mod);
	if (!m && create) {
		m = cJSON_AddObjectToObject(st->doc, mod);
	}
	return m;
}

int rq_lua_store_get(lua_State *L)
{
	const char *key = luaL_checkstring(L, 1);
	cJSON *m = store_mod(L, store_of(L), 0);
	cJSON *v = m ? cJSON_GetObjectItemCaseSensitive(m, key) : NULL;

	if (!v) {
		lua_pushvalue(L, 2);
		return 1;
	}
	if (cJSON_IsBool(v)) {
		lua_pushboolean(L, cJSON_IsTrue(v));
	} else if (cJSON_IsNumber(v)) {
		/* A whole number comes back an integer (2.35.0; it came back a float, 3.0). */
		double d = v->valuedouble;
		if (d <= 9007199254740992.0 && d >= -9007199254740992.0 && d == (double)(long long)d)
			lua_pushinteger(L, (lua_Integer)d);
		else
			lua_pushnumber(L, d);
	} else if (cJSON_IsString(v)) {
		lua_pushstring(L, v->valuestring);
	} else {
		lua_pushvalue(L, 2);
	}
	return 1;
}

int rq_lua_store_set(lua_State *L)
{
	const char *key = luaL_checkstring(L, 1);
	struct store *st = store_of(L);
	cJSON *m;

	if (lua_isnoneornil(L, 2)) {
		m = store_mod(L, st, 0);
		if (m && cJSON_GetObjectItemCaseSensitive(m, key)) {
			cJSON_DeleteItemFromObjectCaseSensitive(m, key);
			store_flush(st);
		}
		return 0;
	}
	m = store_mod(L, st, 1);
	if (!m)
		return luaL_error(L, "store: cannot open");
	cJSON_DeleteItemFromObjectCaseSensitive(m, key);
	if (lua_isboolean(L, 2))
		cJSON_AddBoolToObject(m, key, lua_toboolean(L, 2));
	else if (lua_type(L, 2) == LUA_TNUMBER)
		cJSON_AddNumberToObject(m, key, lua_tonumber(L, 2));
	else if (lua_type(L, 2) == LUA_TSTRING)
		cJSON_AddStringToObject(m, key, lua_tostring(L, 2));
	else
		return luaL_error(L, "store.set: only numbers, strings and booleans can be stored");
	store_flush(st);
	return 0;
}

int rq_lua_store_delete(lua_State *L)
{
	lua_settop(L, 1);
	lua_pushnil(L);
	return rq_lua_store_set(L);
}

int rq_lua_store_keys(lua_State *L)
{
	cJSON *m = store_mod(L, store_of(L), 0);
	cJSON *it;
	int n = 0;

	lua_newtable(L);
	if (!m)
		return 1;
	cJSON_ArrayForEach(it, m) {
		lua_pushstring(L, it->string);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

void rq_store_push_global(lua_State *L)
{
	static const struct { const char *name; lua_CFunction fn; } fns[] = {
		{ "get", rq_lua_store_get }, { "set", rq_lua_store_set },
		{ "delete", rq_lua_store_delete }, { "keys", rq_lua_store_keys },
	};
	int i;

	lua_newtable(L);
	for (i = 0; i < 4; i++) {
		lua_pushlightuserdata(L, &g_store_global);
		lua_pushcclosure(L, fns[i].fn, 1);
		lua_setfield(L, -2, fns[i].name);
	}
}

/* ---- rq.savedata (loader 2.34.0): each mod's data that follows the game's save ----
 * Kept in memory, one object per mod id. modloader_saves.c calls rq_savedata_write when the
 * game has written a slot file (RanceQuestMagnum_030.ASD, the suspend save _930), _read when it
 * has read one, _remove when it has deleted one; the file is the slot's name with .rqmod.json.
 * lua/savedata.lua empties it at the title and copies it into the game's daily backup. The data
 * of a mod that is not loaded stays in the object, so it is written back. */

#define SAVEDATA_DEPTH 16
#define SAVEDATA_INT_MAX 9007199254740992.0 /* 2^53: past it a double loses integers */

static cJSON *g_savedata;

static cJSON *savedata_doc(void)
{
	if (!g_savedata)
		g_savedata = cJSON_CreateObject();
	return g_savedata;
}

/* RanceQuestMagnum_030.ASD -> <save folder>\RanceQuestMagnum_030.rqmod.json (malloc'd). */
static char *savedata_file(const char *slot_file)
{
	char name[RQ_PATH_MAX];
	const char *base = strrchr(slot_file, '\\');
	const char *slash = strrchr(slot_file, '/');
	size_t n;

	if (slash && (!base || slash > base))
		base = slash;
	base = base ? base + 1 : slot_file;
	n = strlen(base);
	if (n > 4 && !strcasecmp(base + n - 4, ".ASD"))
		n -= 4;
	snprintf(name, sizeof name, "%.*s.rqmod.json", (int)n, base);
	return savedir_path(name);
}

void rq_savedata_write(const char *slot_file)
{
	char *path = savedata_file(slot_file);
	cJSON *doc = savedata_doc();
	char *text;

	if (!doc->child) {
		/* Nothing to keep: a file from an older save would come back with this one. */
		if (file_exists(path) && remove_utf8(path))
			rq_log("savedata: cannot remove %s", path);
		free(path);
		return;
	}
	text = cJSON_Print(doc);
	if (!text || !file_write(path, (uint8_t *)text, strlen(text)))
		rq_log("savedata: cannot write %s", path);
	free(text);
	free(path);
}

void rq_savedata_read(const char *slot_file)
{
	char *path = savedata_file(slot_file);
	size_t len = 0;
	char *buf;
	int mods = 0;
	cJSON *it;

	cJSON_Delete(g_savedata);
	g_savedata = NULL;
	if (file_exists(path)) {
		buf = file_read(path, &len);
		if (buf) {
			g_savedata = cJSON_Parse(buf);
			free(buf);
		}
		if (!g_savedata || !cJSON_IsObject(g_savedata)) {
			rq_log("savedata: %s is not a JSON object; this save's mod data starts empty", path);
			cJSON_Delete(g_savedata);
			g_savedata = NULL;
		}
	}
	cJSON_ArrayForEach(it, savedata_doc())
		mods++;
	rq_log("savedata: %d mod%s in %s", mods, mods == 1 ? "" : "s", path);
	free(path);
}

void rq_savedata_remove(const char *slot_file)
{
	char *path = savedata_file(slot_file);
	if (file_exists(path) && remove_utf8(path))
		rq_log("savedata: cannot remove %s", path);
	free(path);
}

/* A Lua value to JSON. Returns NULL with *err set for what cannot be kept. */
static cJSON *savedata_from_lua(lua_State *L, int idx, int depth, const char **err)
{
	idx = lua_absindex(L, idx);
	switch (lua_type(L, idx)) {
	case LUA_TBOOLEAN:
		return cJSON_CreateBool(lua_toboolean(L, idx));
	case LUA_TNUMBER:
		if (lua_isinteger(L, idx)) {
			lua_Integer v = lua_tointeger(L, idx);
			/* Compared as integers: 2^53 + 1 is 2^53 as a double. */
			if (v > ((lua_Integer)1 << 53) || v < -((lua_Integer)1 << 53)) {
				*err = "an integer past 2^53";
				return NULL;
			}
			return cJSON_CreateNumber((double)v);
		} else {
			double d = lua_tonumber(L, idx);
			if (d != d || d > 1.7976931348623157e308 || d < -1.7976931348623157e308) {
				*err = "NaN or an infinite number";
				return NULL;
			}
			return cJSON_CreateNumber(d);
		}
	case LUA_TSTRING: {
		size_t n;
		const char *s = lua_tolstring(L, idx, &n);
		if (strlen(s) != n) {
			*err = "a string with a zero byte";
			return NULL;
		}
		return cJSON_CreateString(s);
	}
	case LUA_TTABLE: {
		lua_Integer count = 0, top = 0;
		int strings = 0, numbers = 0;
		cJSON *out;

		if (depth >= SAVEDATA_DEPTH) {
			*err = "tables nested past 16 levels (or a table inside itself)";
			return NULL;
		}
		luaL_checkstack(L, 4, "savedata");
		lua_pushnil(L);
		while (lua_next(L, idx)) {
			lua_pop(L, 1);
			if (lua_type(L, -1) == LUA_TSTRING) {
				strings++;
			} else if (lua_isinteger(L, -1) && lua_tointeger(L, -1) >= 1) {
				numbers++;
				if (lua_tointeger(L, -1) > top)
					top = lua_tointeger(L, -1);
			} else {
				lua_pop(L, 1);
				*err = "a table key that is not a string or a list index";
				return NULL;
			}
			count++;
		}
		if (strings && numbers) {
			*err = "a table with both string keys and list indexes";
			return NULL;
		}
		if (numbers && top != count) {
			*err = "a list with holes";
			return NULL;
		}
		if (numbers) {
			lua_Integer i;
			out = cJSON_CreateArray();
			for (i = 1; i <= top; i++) {
				cJSON *v;
				lua_rawgeti(L, idx, i);
				v = savedata_from_lua(L, -1, depth + 1, err);
				lua_pop(L, 1);
				if (!v) {
					cJSON_Delete(out);
					return NULL;
				}
				cJSON_AddItemToArray(out, v);
			}
			return out;
		}
		out = cJSON_CreateObject();
		lua_pushnil(L);
		while (lua_next(L, idx)) {
			cJSON *v = savedata_from_lua(L, -1, depth + 1, err);
			if (!v) {
				lua_pop(L, 2);
				cJSON_Delete(out);
				return NULL;
			}
			cJSON_AddItemToObject(out, lua_tostring(L, -2), v);
			lua_pop(L, 1);
		}
		return out;
	}
	default:
		*err = lua_typename(L, lua_type(L, idx));
		return NULL;
	}
}

static void savedata_to_lua(lua_State *L, cJSON *v)
{
	cJSON *it;
	int i = 0;

	luaL_checkstack(L, 4, "savedata");
	if (cJSON_IsBool(v)) {
		lua_pushboolean(L, cJSON_IsTrue(v));
	} else if (cJSON_IsNumber(v)) {
		double d = v->valuedouble;
		if (d <= SAVEDATA_INT_MAX && d >= -SAVEDATA_INT_MAX && d == (double)(long long)d)
			lua_pushinteger(L, (lua_Integer)d);
		else
			lua_pushnumber(L, d);
	} else if (cJSON_IsString(v)) {
		lua_pushstring(L, v->valuestring);
	} else if (cJSON_IsArray(v)) {
		lua_newtable(L);
		cJSON_ArrayForEach(it, v) {
			savedata_to_lua(L, it);
			lua_rawseti(L, -2, ++i);
		}
	} else if (cJSON_IsObject(v)) {
		lua_newtable(L);
		cJSON_ArrayForEach(it, v) {
			lua_pushstring(L, it->string);
			savedata_to_lua(L, it);
			lua_rawset(L, -3);
		}
	} else {
		lua_pushnil(L);
	}
}

static cJSON *savedata_mod(lua_State *L, int create)
{
	const char *mod = mod_of(L);
	cJSON *doc = savedata_doc();
	cJSON *m = cJSON_GetObjectItemCaseSensitive(doc, mod);

	if (m && !cJSON_IsObject(m)) {
		cJSON_DeleteItemFromObjectCaseSensitive(doc, mod);
		m = NULL;
	}
	if (!m && create)
		m = cJSON_AddObjectToObject(doc, mod);
	return m;
}

static int l_savedata_get(lua_State *L)
{
	const char *key = luaL_checkstring(L, 1);
	cJSON *m = savedata_mod(L, 0);
	cJSON *v = m ? cJSON_GetObjectItemCaseSensitive(m, key) : NULL;

	if (!v || cJSON_IsNull(v)) {
		lua_settop(L, 2);
		return 1;
	}
	savedata_to_lua(L, v);
	return 1;
}

static int l_savedata_set(lua_State *L)
{
	const char *key = luaL_checkstring(L, 1);
	const char *err = NULL;
	cJSON *m, *v;

	if (lua_isnoneornil(L, 2)) {
		m = savedata_mod(L, 0);
		if (m)
			cJSON_DeleteItemFromObjectCaseSensitive(m, key);
		return 0;
	}
	v = savedata_from_lua(L, 2, 0, &err);
	if (!v)
		return luaL_error(L, "rq.savedata.set: %s cannot be kept (numbers, strings, booleans and tables of them)",
				  err ? err : "the value");
	m = savedata_mod(L, 1);
	cJSON_DeleteItemFromObjectCaseSensitive(m, key);
	cJSON_AddItemToObject(m, key, v);
	return 0;
}

static int l_savedata_delete(lua_State *L)
{
	lua_settop(L, 1);
	lua_pushnil(L);
	return l_savedata_set(L);
}

static int l_savedata_keys(lua_State *L)
{
	cJSON *m = savedata_mod(L, 0);
	cJSON *it;
	int n = 0;

	lua_newtable(L);
	if (!m)
		return 1;
	cJSON_ArrayForEach(it, m) {
		lua_pushstring(L, it->string);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

/* lua/savedata.lua's own calls: empty the data (the title), and copy a slot's file into the
 * game's backup folder (only the folder's last name is taken: it goes under the save folder's
 * Backup, where the game puts its copy). */
static int l_savedata_clear(lua_State *L)
{
	(void)L;
	cJSON_Delete(g_savedata);
	g_savedata = NULL;
	return 0;
}

static int l_savedata_backup(lua_State *L)
{
	const char *slot_file = luaL_checkstring(L, 1);
	const char *folder = luaL_checkstring(L, 2);
	const char *leaf = folder + strlen(folder);
	char *src = savedata_file(slot_file), *dst, *base, rel[RQ_PATH_MAX];
	int ok = 0;

	while (leaf > folder && leaf[-1] != '\\' && leaf[-1] != '/')
		leaf--;
	/* savedir_path gives '/', the game's own names '\\'. */
	base = src + strlen(src);
	while (base > src && base[-1] != '\\' && base[-1] != '/')
		base--;
	if (*leaf && !strstr(leaf, "..") && file_exists(src)) {
		snprintf(rel, sizeof rel, "Backup\\%s\\%s", leaf, base);
		dst = savedir_path(rel);
		ok = file_copy(src, dst);
		if (!ok)
			rq_log("savedata: cannot copy %s to %s", src, dst);
		free(dst);
	}
	free(src);
	lua_pushboolean(L, ok);
	return 1;
}

extern const char rq_savedata_lua[];
extern const unsigned rq_savedata_lua_len;

/* rq.savedata, then lua/savedata.lua (rq.saves.on_save and on_load, the title, the backup).
 * After rq.ain.hook exists. */
void rq_savedata_open(lua_State *L, int rq_index)
{
	static const struct { const char *name; lua_CFunction fn; } fns[] = {
		{ "get", l_savedata_get }, { "set", l_savedata_set },
		{ "delete", l_savedata_delete }, { "keys", l_savedata_keys },
	};
	int i;

	lua_newtable(L);
	for (i = 0; i < 4; i++) {
		lua_pushcfunction(L, fns[i].fn);
		lua_setfield(L, -2, fns[i].name);
	}
	lua_setfield(L, rq_index, "savedata");

	if (luaL_loadbuffer(L, rq_savedata_lua, rq_savedata_lua_len, "=savedata") != LUA_OK) {
		rq_log("savedata: %s", lua_tostring(L, -1));
		lua_pop(L, 1);
		return;
	}
	lua_pushvalue(L, rq_index);
	lua_pushcfunction(L, l_savedata_clear);
	lua_pushcfunction(L, l_savedata_backup);
	if (lua_pcall(L, 3, 0, 0) != LUA_OK) {
		rq_log("savedata: %s", lua_tostring(L, -1));
		lua_pop(L, 1);
	}
}

#endif /* RQ_MODLOADER */
