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

/* The game's code walked for its texts: which strings it shows and which it uses as names (RQ MOD's
 * rq.game.texts, rq.game.replace_text and language packs; Rance Browser's rance_core carries it
 * unchanged for RQ Scene Editor's translations).
 *
 * One walk over the code keeps the stack of values each instruction takes and gives (libsys4's
 * table, with the VM's counts where the two differ; a call takes its function's parameters) and
 * follows each string from the place the code pushes it (S_PUSH, and a string assigned or compared
 * by a fused instruction) through the variables it is put in (a function's locals and parameters,
 * the globals, a struct's members by its type, an array as one variable, a ref string and what it
 * names), the functions' answers, the strings joined from it (+, %, a part of it), arrays copied
 * and the values two branches leave (a ? b : c). Two strings compared or searched in each other
 * share one verdict, so a text and what it is compared with change together or stay together. Where
 * a string ends:
 *   - shown: the message function's text (message(), which S() calls), the libraries' text calls
 *     (a text sprite, its width, a letter sprite, the GUI parts' texts, the backlog) and the
 *     message boxes;
 *   - a name: a switch on it (its cases are the game's), any other library call that takes a
 *     string (a picture, a file, a sound, a model, a key), any other system call, a function or
 *     method named by a string;
 *   - neither: the logs, a string written into a file, and what the walk cannot follow (a value
 *     worked out, a delegate's call): never a proof either way.
 * A string is shown when one of its places reaches a shown end and none reaches a name; a part of a
 * string (GetPart) carries only a shown end back. Each message line's function is the first that
 * shows it. Each global's and struct member's verdict is kept for the strings a game holds.
 *
 * It reads only the code (struct ain, libsys4); its graph is freed before it returns. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "system4.h"
#include "system4/ain.h"
#include "system4/instructions.h"

#include "rq_texts_walk.h"

const char *const rq_why_text[] = {
	"shown",
	"not shown: the code never shows it as far as RQ MOD follows it",
	"a name: the code switches on it",
	"a name: the code gives it to a library call",
	"a name: the code gives it to a system call",
	"a name: the code calls a function by it",
};

/* The code walked, and what the walk keeps (handed to the caller). */
static struct ain *ain;
static struct rq_text_site *g_sites;
static int g_nsites, g_capsites;
static int32_t *g_msg_fn;      /* each message line's function (the first that shows it) */
static int g_uneven;           /* landings where the stacks differ in depth (the walk lost count) */

/* ---- the graph, while the walk runs ---- */

enum { N_SITE, N_VAR, N_RET, N_JOIN };

#define F_TEXT 1
#define F_NAME 2
#define F_RTEXT 4
#define F_RNAME 8

static uint8_t *g_flag;        /* per node */
static uint8_t *g_nwhy;        /* per node: the name's kind (WHY_*) */
static int16_t *g_nlib, *g_nlfn;
static int g_nnodes, g_capnodes;
static int32_t *g_site_of_node; /* node -> site, or -1 */

static int32_t *g_efrom, *g_eto;
static int g_nedges, g_capedges;

static int32_t *g_local_base;  /* per function */
static int32_t g_global_base, g_ret_base;
static int32_t *g_member_base; /* per struct */

static int new_node(int site)
{
	if (g_nnodes == g_capnodes) {
		g_capnodes = g_capnodes ? g_capnodes * 2 : 1 << 16;
		g_flag = xrealloc(g_flag, (size_t)g_capnodes);
		g_nwhy = xrealloc(g_nwhy, (size_t)g_capnodes);
		g_nlib = xrealloc(g_nlib, (size_t)g_capnodes * sizeof *g_nlib);
		g_nlfn = xrealloc(g_nlfn, (size_t)g_capnodes * sizeof *g_nlfn);
		g_site_of_node = xrealloc(g_site_of_node, (size_t)g_capnodes * sizeof *g_site_of_node);
	}
	g_flag[g_nnodes] = 0;
	g_nwhy[g_nnodes] = 0;
	g_nlib[g_nnodes] = -1;
	g_nlfn[g_nnodes] = -1;
	g_site_of_node[g_nnodes] = site;
	return g_nnodes++;
}

/* An edge that carries only a shown end back (2.90.0): a part of a string (GetPart) reaching a name
 * does not make the whole a name, as a switch on an item's last character (its rank mark) did every
 * item's name. Kept in the from node's bit 30. */
#define EDGE_TEXT_ONLY 0x40000000
#define EDGE_NODE 0x3fffffff

static void edge_flags(int from, int to, int32_t flags)
{
	if (from < 0 || to < 0 || from == to)
		return;
	if (g_nedges == g_capedges) {
		g_capedges = g_capedges ? g_capedges * 2 : 1 << 16;
		g_efrom = xrealloc(g_efrom, (size_t)g_capedges * sizeof *g_efrom);
		g_eto = xrealloc(g_eto, (size_t)g_capedges * sizeof *g_eto);
	}
	g_efrom[g_nedges] = from | flags;
	g_eto[g_nedges] = to;
	g_nedges++;
}

static void edge(int from, int to)
{
	edge_flags(from, to, 0);
}

static void mark_text(int node)
{
	if (node >= 0)
		g_flag[node] |= F_TEXT;
}

static void mark_name(int node, int why, int lib, int lfn)
{
	if (node < 0)
		return;
	if (!(g_flag[node] & F_NAME)) {
		g_nwhy[node] = (uint8_t)why;
		g_nlib[node] = (int16_t)lib;
		g_nlfn[node] = (int16_t)lfn;
	}
	g_flag[node] |= F_NAME;
}

static int new_site_at(uint32_t addr, int argi, int32_t str, int fn)
{
	if (str < 0 || str >= ain->nr_strings)
		return -1;
	if (g_nsites == g_capsites) {
		g_capsites = g_capsites ? g_capsites * 2 : 1 << 14;
		g_sites = xrealloc(g_sites, (size_t)g_capsites * sizeof *g_sites);
	}
	struct rq_text_site *s = &g_sites[g_nsites];
	s->addr = addr;
	s->argi = (uint8_t)argi;
	s->str = str;
	s->orig = str;
	s->lang = 0;
	s->fn = fn;
	s->why = RQ_WHY_NOT_SHOWN;
	s->lib = s->lfn = -1;
	return new_node(g_nsites++);
}

static int new_site(uint32_t addr, int32_t str, int fn)
{
	return new_site_at(addr, 0, str, fn);
}

/* Two strings compared: one verdict for both, so a text and what it is compared with change
 * together or stay together (a node between them, both ways). */
static void same(int a, int b)
{
	if (a < 0 || b < 0 || a == b)
		return;
	int c = new_node(-1);
	edge(a, c);
	edge(c, a);
	edge(b, c);
	edge(c, b);
}

/* ---- the walk's values ---- */

enum {
	K_CODE,    /* worked out */
	K_INT,     /* v: a number */
	K_NODE,    /* v: a string from this node */
	K_LPAGE,   /* the function's locals */
	K_GPAGE,   /* the globals */
	K_SPAGE,   /* t: a struct of this type */
	K_APAGE,   /* v: the array's node; t: its elements' struct type, -1 strings, -2 others; r: rank */
	K_SLOT,    /* v: a string variable's node (its heap slot, for an assignment) */
};

struct tok {
	int8_t kind;
	int8_t r;
	int32_t v, t;
};

struct saved {
	uint32_t addr;
	int depth;
	struct tok *toks;
};

static struct {
	int fn;
	struct tok *stack;
	int depth, cap;
	bool dead;
	struct saved *saved;
	int nsaved, capsaved;
} W;

static void push(struct tok t)
{
	if (W.depth == W.cap) {
		W.cap = W.cap ? W.cap * 2 : 64;
		W.stack = xrealloc(W.stack, (size_t)W.cap * sizeof *W.stack);
	}
	W.stack[W.depth++] = t;
}

static void push_kind(int kind, int32_t v)
{
	push((struct tok){ .kind = (int8_t)kind, .v = v });
}

static struct tok pop(void)
{
	if (W.depth <= 0)
		return (struct tok){ .kind = K_CODE };
	return W.stack[--W.depth];
}

static int node_of(struct tok t)
{
	return t.kind == K_NODE || t.kind == K_SLOT ? t.v : -1;
}

/* A forward jump's stack, for the address it lands on. */
static void save_at(uint32_t addr)
{
	if (W.nsaved == W.capsaved) {
		W.capsaved = W.capsaved ? W.capsaved * 2 : 16;
		W.saved = xrealloc(W.saved, (size_t)W.capsaved * sizeof *W.saved);
	}
	struct saved *s = &W.saved[W.nsaved++];
	s->addr = addr;
	s->depth = W.depth;
	s->toks = W.depth ? xmalloc((size_t)W.depth * sizeof *s->toks) : NULL;
	if (W.depth)
		memcpy(s->toks, W.stack, (size_t)W.depth * sizeof *s->toks);
}

/* Two values met where branches join: one string from either. */
static struct tok merge_tok(struct tok a, struct tok b)
{
	int na = a.kind == K_NODE ? a.v : -1, nb = b.kind == K_NODE ? b.v : -1;
	if (na >= 0 && nb >= 0 && na != nb) {
		int j = new_node(-1);
		edge(na, j);
		edge(nb, j);
		return (struct tok){ .kind = K_NODE, .v = j };
	}
	if (na >= 0)
		return a;
	if (nb >= 0)
		return b;
	if (a.kind == b.kind && a.v == b.v && a.t == b.t)
		return a;
	return a.kind == K_CODE ? b : a;
}

/* At an address a forward jump lands on: the stacks the jumps left, met with the code's own. */
static void land(uint32_t addr)
{
	for (int i = 0; i < W.nsaved; i++) {
		struct saved *s = &W.saved[i];
		if (s->addr != addr)
			continue;
		if (W.dead) {
			W.depth = 0;
			for (int k = 0; k < s->depth; k++)
				push(s->toks[k]);
			W.dead = false;
		} else if (s->depth == W.depth) {
			for (int k = 0; k < W.depth; k++)
				W.stack[k] = merge_tok(W.stack[k], s->toks[k]);
		} else {
			g_uneven++;
		}
		free(s->toks);
		W.saved[i] = W.saved[--W.nsaved];
		i--;
	}
}

static void begin_function(int fn)
{
	for (int i = 0; i < W.nsaved; i++)
		free(W.saved[i].toks);
	W.nsaved = 0;
	W.depth = 0;
	W.dead = false;
	W.fn = fn;
}

/* ---- variables ---- */

static int local_node(int fn, int k)
{
	if (fn < 0 || fn >= ain->nr_functions || k < 0 || k >= ain->functions[fn].nr_vars)
		return -1;
	return g_local_base[fn] + k;
}

static int global_node(int k)
{
	return k >= 0 && k < ain->nr_globals ? g_global_base + k : -1;
}

static int member_node(int st, int k)
{
	if (st < 0 || st >= ain->nr_structures || k < 0 || k >= ain->structures[st].nr_members)
		return -1;
	return g_member_base[st] + k;
}

static int this_struct(void)
{
	return W.fn >= 0 ? ain->functions[W.fn].struct_type : -1;
}

/* The value of a variable of this type at this node, as REF gives it (ref = true) or S_REF. */
static struct tok var_value(int node, const struct ain_type *type, bool ref)
{
	struct tok t = { .kind = K_CODE };
	if (node < 0 || !type)
		return t;
	switch (type->data) {
	case AIN_STRING:
	case AIN_REF_STRING:
		t.kind = ref ? K_SLOT : K_NODE;
		t.v = node;
		break;
	case AIN_STRUCT:
	case AIN_REF_STRUCT:
		if (ref) {
			t.kind = K_SPAGE;
			t.t = type->struc;
		}
		break;
	case AIN_ARRAY_STRING:
	case AIN_REF_ARRAY_STRING:
	case AIN_ARRAY_STRUCT:
	case AIN_REF_ARRAY_STRUCT:
		if (ref) {
			bool str = type->data == AIN_ARRAY_STRING || type->data == AIN_REF_ARRAY_STRING;
			t.kind = K_APAGE;
			t.v = node;
			t.t = str ? -1 : type->struc;
			t.r = (int8_t)(type->rank > 0 ? type->rank : 1);
		}
		break;
	default:
		break;
	}
	return t;
}

/* The variable a page and an index name: its node, and its value as REF or S_REF gives it. */
static struct tok deref(struct tok page, struct tok idx, bool ref, int *node_out)
{
	int node = -1;
	const struct ain_type *type = NULL;
	if (node_out)
		*node_out = -1;
	if (page.kind == K_LPAGE && idx.kind == K_INT) {
		node = local_node(W.fn, idx.v);
		if (node >= 0)
			type = &ain->functions[W.fn].vars[idx.v].type;
	} else if (page.kind == K_GPAGE && idx.kind == K_INT) {
		node = global_node(idx.v);
		if (node >= 0)
			type = &ain->globals[idx.v].type;
	} else if (page.kind == K_SPAGE && idx.kind == K_INT) {
		node = member_node(page.t, idx.v);
		if (node >= 0)
			type = &ain->structures[page.t].members[idx.v].type;
	} else if (page.kind == K_APAGE) {
		/* an element: the array's own node */
		node = page.v;
		if (node_out)
			*node_out = node;
		if (page.r > 1) {
			struct tok t = page;
			t.r--;
			return ref ? t : (struct tok){ .kind = K_CODE };
		}
		if (page.t == -1)
			return (struct tok){ .kind = ref ? K_SLOT : K_NODE, .v = node };
		if (page.t >= 0 && ref)
			return (struct tok){ .kind = K_SPAGE, .t = page.t };
		return (struct tok){ .kind = K_CODE };
	}
	if (node_out)
		*node_out = node;
	return var_value(node, type, ref);
}

static int slots_of(enum ain_data_type t)
{
	switch (t) {
	case AIN_REF_INT:
	case AIN_REF_LONG_INT:
	case AIN_REF_BOOL:
	case AIN_REF_FLOAT:
		return 2;
	case AIN_VOID:
		return 0;
	default:
		return 1;
	}
}

static void push_return(const struct ain_type *type, int ret_node)
{
	switch (type->data) {
	case AIN_STRING:
		push_kind(K_NODE, ret_node);
		return;
	case AIN_STRUCT:
	case AIN_REF_STRUCT:
		push((struct tok){ .kind = K_SPAGE, .t = type->struc });
		return;
	default:
		for (int i = slots_of(type->data); i > 0; i--)
			push_kind(K_CODE, 0);
	}
}

static bool is_string_type(enum ain_data_type t)
{
	return t == AIN_STRING || t == AIN_REF_STRING;
}

/* ---- the ends ---- */

enum { END_NAME, END_TEXT, END_NONE };

/* A library call's string argument: shown, a name, or neither. */
static int library_end(int lib, int f, int arg, bool *flows)
{
	const char *ln = ain->libraries[lib].name, *fn = ain->libraries[lib].functions[f].name;
	*flows = false;
	if (!ln || !fn)
		return END_NAME;
	if (!strcmp(ln, "ChipmunkSpriteEngine")) {
		if ((!strcmp(fn, "SP_SetTextSprite") && arg == 1) || (!strcmp(fn, "SP_GetFontWidth") && arg == 0) ||
		    (!strcmp(fn, "CharSprite_SetChar") && arg == 1))
			return END_TEXT;
		if (!strcmp(fn, "StringPopFront")) {
			*flows = true;   /* the source's first letter into the destination */
			return END_NONE;
		}
		if (!strcmp(fn, "Error") || !strncmp(fn, "Debug_", 6) || !strcmp(fn, "GAME_MSG_Get") ||
		    !strcmp(fn, "IntToZenkaku") || !strcmp(fn, "IntToHankaku") || !strcmp(fn, "CharSprite_GetChar"))
			return END_NONE;
	} else if (!strcmp(ln, "GoatGUIEngine")) {
		if ((!strcmp(fn, "SetText") && arg == 1) || (!strcmp(fn, "AddPartsText") && arg == 1) ||
		    (!strcmp(fn, "AddDrawTextToPartsConstructionProcess") && arg == 3))
			return END_TEXT;
		if (!strncmp(fn, "Get", 3))
			return END_NONE;
	} else if (!strcmp(ln, "AnteaterADVEngine")) {
		if (!strcmp(fn, "ADVLogList_AddText"))
			return END_TEXT;
		return END_NONE;
	} else if (!strcmp(ln, "OutputLog") && !strcmp(fn, "Output")) {
		return END_NONE;
	} else if (!strcmp(ln, "CrayfishLogViewer")) {
		return END_NONE;
	} else if ((!strcmp(ln, "File2") || !strcmp(ln, "VSFile")) && !strncmp(fn, "WriteString", 11)) {
		return END_NONE;
	} else if (!strcmp(ln, "CommonSystemData") && !strcmp(fn, "SetDataString") && arg == 1) {
		return END_NONE;
	}
	return END_NAME;
}

/* A system call's string argument: the message boxes show it, a log neither, the rest name. */
static int system_end(int s)
{
	const char *n = syscalls[s].name;
	if (!n)
		return END_NAME;
	if (strstr(n, "MsgBox") || !strcmp(n, "system.Error"))
		return END_TEXT;
	if (!strcmp(n, "system.Output"))
		return END_NONE;
	return END_NAME;
}

static void end_at(struct tok t, int end, int why, int lib, int lfn)
{
	int n = node_of(t);
	if (n < 0)
		return;
	if (end == END_TEXT)
		mark_text(n);
	else if (end == END_NAME)
		mark_name(n, why, lib, lfn);
}

/* ---- the calls ---- */

static void call_function(int f, bool method)
{
	const struct ain_function *fn = &ain->functions[f];
	int n = fn->nr_args;
	struct tok *args = n > 0 ? xmalloc((size_t)n * sizeof *args) : NULL;
	for (int k = n - 1; k >= 0; k--)
		args[k] = pop();
	for (int k = 0; k < n; k++) {
		const struct ain_variable *v = &fn->vars[k];
		enum ain_data_type ty = v->type.data;
		if ((ty == AIN_ARRAY_STRING || ty == AIN_REF_ARRAY_STRING) && args[k].kind == K_APAGE && args[k].t == -1) {
			/* an array of strings: the caller's and the parameter, both ways */
			edge(args[k].v, local_node(f, k));
			edge(local_node(f, k), args[k].v);
			continue;
		}
		if (!is_string_type(ty))
			continue;
		int from = node_of(args[k]), to = local_node(f, k);
		if (from < 0)
			continue;
		if (f == ain->msgf) {
			mark_text(from);
			continue;
		}
		edge(from, to);
		if (v->type.data == AIN_REF_STRING && args[k].kind == K_SLOT)
			edge(to, from);   /* written through the reference */
	}
	free(args);
	if (method)
		pop();
	push_return(&fn->return_type, g_ret_base + f);
}

static void call_library(int lib, int f)
{
	if (lib < 0 || lib >= ain->nr_libraries || f < 0 || f >= ain->libraries[lib].nr_functions) {
		W.dead = true;
		W.depth = 0;
		return;
	}
	const struct ain_hll_function *h = &ain->libraries[lib].functions[f];
	int nslots = 0;
	for (int i = 0; i < h->nr_arguments; i++)
		nslots += slots_of(h->arguments[i].type.data);
	struct tok *t = nslots > 0 ? xmalloc((size_t)nslots * sizeof *t) : NULL;
	for (int k = nslots - 1; k >= 0; k--)
		t[k] = pop();
	int slot = 0, src = -1, dst = -1;
	for (int i = 0; i < h->nr_arguments; i++) {
		enum ain_data_type ty = h->arguments[i].type.data;
		if (is_string_type(ty)) {
			bool flows;
			int end = library_end(lib, f, i, &flows);
			if (ty == AIN_REF_STRING && end == END_NAME)
				end = END_NONE;   /* a reference is mostly where the call writes */
			end_at(t[slot], end, RQ_WHY_LIBRARY, lib, f);
			if (flows) {
				if (i == 0)
					dst = node_of(t[slot]);
				else if (i == 1)
					src = node_of(t[slot]);
			}
		}
		slot += slots_of(ty);
	}
	if (src >= 0 && dst >= 0)
		edge(src, dst);
	free(t);
	enum ain_data_type rt = h->return_type.data;
	for (int i = slots_of(rt); i > 0; i--)
		push_kind(K_CODE, 0);
}

static void call_system(int s)
{
	if (s < 0 || s >= NR_SYSCALLS) {
		W.dead = true;
		W.depth = 0;
		return;
	}
	int n = (int)syscalls[s].nr_args;
	struct tok t[8];
	for (int k = n - 1; k >= 0; k--) {
		struct tok v = pop();
		if (k < 8)
			t[k] = v;
	}
	for (int k = 0; k < n && k < 6; k++)
		if (is_string_type(syscalls[s].argtypes[k]))
			end_at(t[k], system_end(s), RQ_WHY_SYSTEM, -1, -1);
	for (int i = slots_of(syscalls[s].return_type.data); i > 0; i--)
		push_kind(K_CODE, 0);
}

/* ---- the walk ---- */

static int32_t at32(const uint8_t *p)
{
	return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

static void generic(int op, uint32_t here, const uint8_t *arg)
{
	const struct instruction *in = &instructions[op];
	int nin = in->nr_stack_args, nout = in->nr_stack_out;
	/* where libsys4's table and the VM differ, the VM's count */
	switch (op) {
	case A_COPY:
	case A_FILL:
	case A_NUMOF:
	case A_REF:
	case SH_STRUCTREF_GT_IMM:
		nout = 1;
		break;
	case FTOS:
		nin = 2;
		break;
	case DG_ERASE:
		nin = 3;
		break;
	default:
		break;
	}
	for (int i = 0; i < nin; i++)
		pop();
	for (int a = 0; a < in->nr_args; a++)
		if (in->args[a] == T_ADDR) {
			uint32_t to = (uint32_t)at32(arg + a * 4);
			if (to > here)
				save_at(to);
		}
	for (int i = 0; i < nout; i++)
		push_kind(K_CODE, 0);
}

static void walk_code(void)
{
	const uint8_t *c = ain->code;
	size_t size = ain->code_size;
	uint8_t *targets = xcalloc(size / 8 + 1, 1);
	for (size_t p = 0; p + 2 <= size; ) {
		int op = c[p] | c[p + 1] << 8;
		if (op >= NR_OPCODES)
			break;
		int width = instruction_width(op);
		if (width <= 0 || p + (size_t)width > size)
			break;
		const struct instruction *in = &instructions[op];
		for (int a = 0; a < in->nr_args; a++)
			if (in->args[a] == T_ADDR) {
				int32_t t = at32(c + p + 2 + a * 4);
				if (t >= 0 && (size_t)t < size)
					targets[t >> 3] |= (uint8_t)(1 << (t & 7));
			}
		p += (size_t)width;
	}

	begin_function(-1);
	bool lost = false;
	for (size_t p = 0; p + 2 <= size; ) {
		int op = c[p] | c[p + 1] << 8;
		if (op >= NR_OPCODES)
			break;
		int width = instruction_width(op);
		if (width <= 0 || p + (size_t)width > size)
			break;
		uint32_t here = (uint32_t)p, next = (uint32_t)(p + width);
		const uint8_t *arg = c + p + 2;
		p = next;
		if (op == FUNC) {
			int fn = at32(arg);
			begin_function(fn >= 0 && fn < ain->nr_functions ? fn : -1);
			lost = false;
			continue;
		}
		if (op == ENDFUNC || op == _EOF) {
			begin_function(-1);
			continue;
		}
		if (W.fn < 0)
			continue;
		if (op == _MSG) {
			int m = at32(arg);
			if (m >= 0 && m < ain->nr_messages && g_msg_fn[m] < 0)
				g_msg_fn[m] = W.fn;
			continue;
		}
		if (lost)
			continue;
		if (targets[here >> 3] & (1 << (here & 7)))
			land(here);

		struct tok a, b, d;
		int n;
		switch (op) {
		case PUSH:
			push_kind(K_INT, at32(arg));
			break;
		case S_PUSH:
			push_kind(K_NODE, new_site(here, at32(arg), W.fn));
			if (W.stack[W.depth - 1].v < 0)
				W.stack[W.depth - 1].kind = K_CODE;
			break;
		case PUSHLOCALPAGE:
			push_kind(K_LPAGE, 0);
			break;
		case PUSHGLOBALPAGE:
			push_kind(K_GPAGE, 0);
			break;
		case PUSHSTRUCTPAGE:
			push((struct tok){ .kind = K_SPAGE, .t = this_struct() });
			break;
		case SH_LOCALREF:
			push(deref((struct tok){ .kind = K_LPAGE }, (struct tok){ .kind = K_INT, .v = at32(arg) }, true, NULL));
			break;
		case SH_GLOBALREF:
			push(deref((struct tok){ .kind = K_GPAGE }, (struct tok){ .kind = K_INT, .v = at32(arg) }, true, NULL));
			break;
		case SH_STRUCTREF:
			push(deref((struct tok){ .kind = K_SPAGE, .t = this_struct() },
			           (struct tok){ .kind = K_INT, .v = at32(arg) }, true, NULL));
			break;
		case SH_STRUCT_S_REF:
			push(deref((struct tok){ .kind = K_SPAGE, .t = this_struct() },
			           (struct tok){ .kind = K_INT, .v = at32(arg) }, false, NULL));
			break;
		case SH_STRUCT_SR_REF:
			push((struct tok){ .kind = K_SPAGE, .t = at32(arg + 4) });
			break;
		case SH_STRUCTREF2: {
			struct tok m = deref((struct tok){ .kind = K_SPAGE, .t = this_struct() },
			                     (struct tok){ .kind = K_INT, .v = at32(arg) }, true, NULL);
			push(deref(m, (struct tok){ .kind = K_INT, .v = at32(arg + 4) }, true, NULL));
			break;
		}
		case SH_LOCAL_S_REF:
			push(deref((struct tok){ .kind = K_LPAGE }, (struct tok){ .kind = K_INT, .v = at32(arg) }, false, NULL));
			break;
		case SH_GLOBAL_S_REF:
			push(deref((struct tok){ .kind = K_GPAGE }, (struct tok){ .kind = K_INT, .v = at32(arg) }, false, NULL));
			break;
		case SH_S_ASSIGN_REF: {
			int node;
			b = pop();
			a = pop();
			d = pop();
			deref(a, b, true, &node);
			edge(node, node_of(d));
			break;
		}
		case SH_REF_STRUCTREF2: {
			a = pop();
			struct tok m = deref(a, (struct tok){ .kind = K_INT, .v = at32(arg) }, true, NULL);
			push(deref(m, (struct tok){ .kind = K_INT, .v = at32(arg + 4) }, true, NULL));
			break;
		}
		case SH_STRUCTREF3: {
			struct tok m = deref((struct tok){ .kind = K_SPAGE, .t = this_struct() },
			                     (struct tok){ .kind = K_INT, .v = at32(arg) }, true, NULL);
			m = deref(m, (struct tok){ .kind = K_INT, .v = at32(arg + 4) }, true, NULL);
			push(deref(m, (struct tok){ .kind = K_INT, .v = at32(arg + 8) }, true, NULL));
			break;
		}
		case S_REF2:
			a = pop();
			push(deref(a, (struct tok){ .kind = K_INT, .v = at32(arg) }, false, NULL));
			break;
		case SR_REF:
			pop();
			pop();
			push((struct tok){ .kind = K_SPAGE, .t = at32(arg) });
			break;
		case SR_REF2:
			pop();
			push((struct tok){ .kind = K_SPAGE, .t = at32(arg) });
			break;
		case REF:
			b = pop();
			a = pop();
			push(deref(a, b, true, NULL));
			break;
		case S_REF:
			b = pop();
			a = pop();
			push(deref(a, b, false, NULL));
			break;
		case DUP:
			a = pop();
			push(a);
			push(a);
			break;
		case DUP2:
			b = pop();
			a = pop();
			push(a);
			push(b);
			push(a);
			push(b);
			break;
		case DUP_X2: {
			struct tok cc = pop();
			b = pop();
			a = pop();
			push(cc);
			push(a);
			push(b);
			push(cc);
			break;
		}
		case DUP2_X1: {
			struct tok cc = pop();
			b = pop();
			a = pop();
			push(b);
			push(cc);
			push(a);
			push(b);
			push(cc);
			break;
		}
		case DUP_U2:
			b = pop();
			a = pop();
			push(a);
			push(b);
			push(a);
			break;
		case SWAP:
			b = pop();
			a = pop();
			push(b);
			push(a);
			break;
		case S_ASSIGN:
			b = pop();
			a = pop();
			edge(node_of(b), node_of(a));
			push(b);
			break;
		case S_PLUSA:
		case S_PLUSA2:
			b = pop();
			a = pop();
			edge(node_of(b), node_of(a));
			push_kind(a.kind == K_SLOT ? K_NODE : K_CODE, a.v);
			break;
		case SH_S_ASSIGN_STR0:
			a = pop();
			edge(new_site(here, at32(arg), W.fn), node_of(a));
			break;
		case SH_SASSIGN_LOCALSREF:
			a = pop();
			edge(local_node(W.fn, at32(arg)), node_of(a));
			break;
		case SH_SASSIGN_STRUCTSREF:
			a = pop();
			edge(member_node(this_struct(), at32(arg)), node_of(a));
			break;
		case SH_SASSIGN_GLOBALSREF:
			a = pop();
			edge(global_node(at32(arg)), node_of(a));
			break;
		case SH_LOCALREF_SASSIGN_LOCALSREF:
			edge(local_node(W.fn, at32(arg + 4)), local_node(W.fn, at32(arg)));
			break;
		case SH_STRUCTREF_SASSIGN_LOCALSREF:
			edge(local_node(W.fn, at32(arg + 4)), member_node(this_struct(), at32(arg)));
			break;
		case SH_LOCAL_APUSHBACK_LOCALSREF:
			edge(local_node(W.fn, at32(arg + 4)), local_node(W.fn, at32(arg)));
			break;
		case SH_GLOBAL_APUSHBACK_LOCALSREF:
			edge(local_node(W.fn, at32(arg + 4)), global_node(at32(arg)));
			break;
		case SH_STRUCT_APUSHBACK_LOCALSREF:
			edge(local_node(W.fn, at32(arg + 4)), member_node(this_struct(), at32(arg)));
			break;
		case A_PUSHBACK: {
			int node;
			d = pop();
			b = pop();
			a = pop();
			deref(a, b, true, &node);
			edge(node_of(d), node);
			break;
		}
		case A_INSERT: {
			int node;
			d = pop();
			pop();
			b = pop();
			a = pop();
			deref(a, b, true, &node);
			edge(node_of(d), node);
			break;
		}
		case ASSIGN: {
			/* a string's slot put in a variable: a ref string made to name another string */
			int node;
			d = pop();
			b = pop();
			a = pop();
			deref(a, b, true, &node);
			if (node_of(d) >= 0 && node >= 0) {
				edge(node_of(d), node);
				edge(node, node_of(d));
			}
			push(d);
			break;
		}
		case A_COPY: {
			/* dst (page, var), dst's index, src (the array), src's index, the count */
			int node;
			pop();
			pop();
			d = pop();
			pop();
			b = pop();
			a = pop();
			deref(a, b, true, &node);
			if (d.kind == K_APAGE)
				edge(d.v, node);
			push_kind(K_CODE, 0);
			break;
		}
		case A_REF:
			/* a copy of the array: its strings the same */
			a = pop();
			push(a.kind == K_APAGE ? a : (struct tok){ .kind = K_CODE });
			break;
		case A_FIND: {
			struct tok t6[6];
			for (int k = 5; k >= 0; k--)
				t6[k] = pop();
			int node;
			deref(t6[0], t6[1], true, &node);
			same(node, node_of(t6[4]));
			push_kind(K_CODE, 0);
			break;
		}
		case S_ADD: {
			b = pop();
			a = pop();
			int j = new_node(-1);
			edge(node_of(a), j);
			edge(node_of(b), j);
			push_kind(K_NODE, j);
			break;
		}
		case S_MOD: {
			n = instructions[op].nr_stack_args;
			struct tok t3[4] = { { .kind = K_CODE }, { .kind = K_CODE }, { .kind = K_CODE }, { .kind = K_CODE } };
			for (int k = n - 1; k >= 0; k--) {
				struct tok v = pop();
				if (k < 4)
					t3[k] = v;
			}
			int j = new_node(-1);
			edge(node_of(t3[0]), j);
			if (t3[1].kind == K_NODE)
				edge(t3[1].v, j);
			push_kind(K_NODE, j);
			break;
		}
		case S_GETPART: {
			pop();
			pop();
			a = pop();
			int j = new_node(-1);
			edge_flags(node_of(a), j, EDGE_TEXT_ONLY);
			push_kind(K_NODE, j);
			break;
		}
		case S_EQUALE:
		case S_NOTE:
		case S_LT:
		case S_GT:
		case S_LTE:
		case S_GTE:
		case S_FIND:
			b = pop();
			a = pop();
			same(node_of(a), node_of(b));
			push_kind(K_CODE, 0);
			break;
		case STRSWITCH:
			a = pop();
			end_at(a, END_NAME, RQ_WHY_COMPARED, -1, -1);
			W.depth = 0;
			W.dead = true;
			break;
		case SH_IF_SREF_NE_STR0: {
			int node;
			b = pop();
			a = pop();
			deref(a, b, true, &node);
			same(node, new_site(here, at32(arg), W.fn));
			uint32_t to = (uint32_t)at32(arg + 4);
			if (to > here)
				save_at(to);
			break;
		}
		case SH_LOCALSREF_EQ_STR0:
		case SH_LOCALSREF_NE_STR0:
			same(local_node(W.fn, at32(arg)), new_site_at(here, 1, at32(arg + 4), W.fn));
			push_kind(K_CODE, 0);
			break;
		case SH_STRUCTSREF_NE_STR0:
			same(member_node(this_struct(), at32(arg)), new_site_at(here, 1, at32(arg + 4), W.fn));
			push_kind(K_CODE, 0);
			break;
		case SH_GLOBALSREF_NE_STR0:
			same(global_node(at32(arg)), new_site_at(here, 1, at32(arg + 4), W.fn));
			push_kind(K_CODE, 0);
			break;
		case SH_STRUCTSREF_EQ_LOCALSREF:
		case SH_STRUCTSREF_NE_LOCALSREF:
			same(member_node(this_struct(), at32(arg)), local_node(W.fn, at32(arg + 4)));
			push_kind(K_CODE, 0);
			break;
		case FT_ASSIGNS:
		case DG_STR_TO_METHOD: {
			n = instructions[op].nr_stack_args;
			int at = op == FT_ASSIGNS ? 2 : 0;
			struct tok t4[4] = { { .kind = K_CODE }, { .kind = K_CODE }, { .kind = K_CODE }, { .kind = K_CODE } };
			for (int k = n - 1; k >= 0; k--) {
				struct tok v = pop();
				if (k < 4)
					t4[k] = v;
			}
			end_at(t4[at], END_NAME, RQ_WHY_FUNCTION, -1, -1);
			for (int i = 0; i < instructions[op].nr_stack_out; i++)
				push_kind(K_CODE, 0);
			break;
		}
		case CALLFUNC:
		case CALLMETHOD: {
			int f = at32(arg);
			if (f < 0 || f >= ain->nr_functions) {
				lost = true;
				break;
			}
			call_function(f, op == CALLMETHOD);
			break;
		}
		case CALLHLL:
			call_library(at32(arg), at32(arg + 4));
			break;
		case CALLSYS:
			call_system(at32(arg));
			break;
		case RETURN:
			a = W.depth > 0 ? W.stack[W.depth - 1] : (struct tok){ .kind = K_CODE };
			if (is_string_type(ain->functions[W.fn].return_type.data))
				edge(node_of(a), g_ret_base + W.fn);
			W.depth = 0;
			W.dead = true;
			break;
		case JUMP: {
			uint32_t to = (uint32_t)at32(arg);
			if (to > here)
				save_at(to);
			W.depth = 0;
			W.dead = true;
			break;
		}
		case SWITCH:
			pop();
			W.depth = 0;
			W.dead = true;
			break;
		case CALLONJUMP:
			a = pop();
			end_at(a, END_NAME, RQ_WHY_FUNCTION, -1, -1);
			W.depth = 0;
			break;
		case CALLFUNC2:
		case A_ALLOC:
		case A_REALLOC:
		case SJUMP:
		case DG_CALLBEGIN:
		case DG_CALL:
			/* a count the walk cannot know: start again from nothing */
			W.depth = 0;
			break;
		default:
			generic(op, here, arg);
			break;
		}
		if (W.dead && op != JUMP && op != RETURN && op != SWITCH && op != STRSWITCH)
			W.dead = false;
	}
	begin_function(-1);
	free(targets);
}

/* Which nodes reach a shown end and which a name, against the edges. */
static void reach(void)
{
	int32_t *start = xcalloc((size_t)g_nnodes + 1, sizeof *start);
	int32_t *list = xmalloc((size_t)(g_nedges ? g_nedges : 1) * sizeof *list);
	for (int e = 0; e < g_nedges; e++)
		start[g_eto[e] + 1]++;
	for (int i = 0; i < g_nnodes; i++)
		start[i + 1] += start[i];
	int32_t *fill = xmalloc((size_t)(g_nnodes ? g_nnodes : 1) * sizeof *fill);
	memcpy(fill, start, (size_t)g_nnodes * sizeof *fill);
	for (int e = 0; e < g_nedges; e++)
		list[fill[g_eto[e]]++] = g_efrom[e];
	free(fill);

	int32_t *queue = xmalloc((size_t)(g_nnodes ? g_nnodes : 1) * sizeof *queue);
	for (int pass = 0; pass < 2; pass++) {
		uint8_t seed = pass ? F_NAME : F_TEXT, got = pass ? F_RNAME : F_RTEXT;
		int head = 0, tail = 0;
		for (int i = 0; i < g_nnodes; i++)
			if (g_flag[i] & seed) {
				g_flag[i] |= got;
				queue[tail++] = i;
			}
		while (head < tail) {
			int x = queue[head++];
			for (int k = start[x]; k < start[x + 1]; k++) {
				if (pass && (list[k] & EDGE_TEXT_ONLY))
					continue;
				int y = list[k] & EDGE_NODE;
				if (g_flag[y] & got)
					continue;
				g_flag[y] |= got;
				if (pass && !(g_flag[y] & F_NAME)) {
					g_nwhy[y] = g_nwhy[x];
					g_nlib[y] = g_nlib[x];
					g_nlfn[y] = g_nlfn[x];
				}
				queue[tail++] = y;
			}
		}
	}
	free(queue);
	free(start);
	free(list);

	for (int i = 0; i < g_nnodes; i++) {
		int s = g_site_of_node[i];
		if (s < 0)
			continue;
		if (g_flag[i] & F_RNAME) {
			g_sites[s].why = g_nwhy[i];
			g_sites[s].lib = g_nlib[i];
			g_sites[s].lfn = g_nlfn[i];
		} else if (g_flag[i] & F_RTEXT) {
			g_sites[s].why = RQ_WHY_SHOWN;
		}
	}
}

static uint8_t var_verdict(int node)
{
	return (uint8_t)(((g_flag[node] & F_RTEXT) ? RQ_VAR_TEXT : 0) | ((g_flag[node] & F_RNAME) ? RQ_VAR_NAME : 0));
}

bool rq_texts_walk_code(struct ain *code, struct rq_texts_walk *out)
{
	memset(out, 0, sizeof *out);
	if (!code)
		return false;
	ain = code;
	g_sites = NULL;
	g_nsites = g_capsites = 0;
	g_uneven = 0;
	g_msg_fn = xmalloc((size_t)(ain->nr_messages > 0 ? ain->nr_messages : 1) * sizeof *g_msg_fn);
	for (int i = 0; i < ain->nr_messages; i++)
		g_msg_fn[i] = -1;
	g_local_base = xmalloc((size_t)(ain->nr_functions > 0 ? ain->nr_functions : 1) * sizeof *g_local_base);
	g_member_base = xmalloc((size_t)(ain->nr_structures > 0 ? ain->nr_structures : 1) * sizeof *g_member_base);
	int n = 0;
	for (int f = 0; f < ain->nr_functions; f++) {
		g_local_base[f] = n;
		n += ain->functions[f].nr_vars;
	}
	g_global_base = n;
	n += ain->nr_globals;
	for (int s = 0; s < ain->nr_structures; s++) {
		g_member_base[s] = n;
		n += ain->structures[s].nr_members;
	}
	g_ret_base = n;
	n += ain->nr_functions;
	for (int i = 0; i < n; i++)
		new_node(-1);

	walk_code();
	reach();

	/* Each global's and struct member's verdict, for the strings a game holds. */
	int nm = 0;
	int32_t *member = xmalloc((size_t)(ain->nr_structures > 0 ? ain->nr_structures : 1) * sizeof *member);
	for (int st = 0; st < ain->nr_structures; st++) {
		member[st] = ain->nr_globals + nm;
		nm += ain->structures[st].nr_members;
	}
	uint8_t *flags = xcalloc((size_t)ain->nr_globals + (size_t)nm + 1, 1);
	for (int k = 0; k < ain->nr_globals; k++)
		flags[k] = var_verdict(g_global_base + k);
	for (int st = 0; st < ain->nr_structures; st++)
		for (int k = 0; k < ain->structures[st].nr_members; k++)
			flags[member[st] + k] = var_verdict(g_member_base[st] + k);

	out->sites = g_sites;
	out->nsites = g_nsites;
	out->msg_fn = g_msg_fn;
	out->nmsg = ain->nr_messages;
	out->var_flags = flags;
	out->var_member = member;
	for (int i = 0; i < g_nsites; i++) {
		if (g_sites[i].why == RQ_WHY_SHOWN)
			out->shown++;
		else if (g_sites[i].why != RQ_WHY_NOT_SHOWN)
			out->names++;
	}
	out->values = g_nnodes;
	out->flows = g_nedges;
	out->uneven = g_uneven;

	free(g_flag); free(g_nwhy); free(g_nlib); free(g_nlfn); free(g_site_of_node);
	free(g_efrom); free(g_eto); free(g_local_base); free(g_member_base);
	free(W.stack); free(W.saved);
	g_flag = g_nwhy = NULL;
	g_nlib = g_nlfn = NULL;
	g_site_of_node = g_efrom = g_eto = g_local_base = g_member_base = NULL;
	memset(&W, 0, sizeof W);
	g_nnodes = g_capnodes = g_nedges = g_capedges = 0;
	g_sites = NULL;
	g_msg_fn = NULL;
	g_nsites = g_capsites = 0;
	ain = NULL;
	return true;
}

void rq_texts_walk_free(struct rq_texts_walk *w)
{
	free(w->sites);
	free(w->msg_fn);
	free(w->var_flags);
	free(w->var_member);
	memset(w, 0, sizeof *w);
}
