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

/* The game's code walked for its texts (src/rq_texts_walk.c): which strings it shows and which it
 * uses as names, each message line's function, each global's and member's verdict. Shared with
 * Rance Browser's rance_core unchanged. */
#ifndef RQ_TEXTS_WALK_H
#define RQ_TEXTS_WALK_H

#include <stdint.h>
#include <stdbool.h>

struct ain;

/* Why a string of the code is or is not shown. */
enum {
	RQ_WHY_SHOWN = 0,
	RQ_WHY_NOT_SHOWN,     /* reached no shown end */
	RQ_WHY_COMPARED,      /* switched on (a switch's cases are the game's) */
	RQ_WHY_LIBRARY,       /* a library call's name (a picture, a file, ...) */
	RQ_WHY_SYSTEM,        /* a system call's */
	RQ_WHY_FUNCTION,      /* a function named by a string */
};

/* Each RQ_WHY_ in words: "shown", "a name: the code switches on it", ... */
extern const char *const rq_why_text[];

/* A place of the code that pushes a string. */
struct rq_text_site {
	uint32_t addr;     /* the instruction whose argument argi is the string */
	int32_t str;       /* its string now */
	int32_t orig;      /* the string the code held before any change (a language pack's key) */
	uint8_t argi;
	uint8_t lang;      /* str is a language pack's, not a mod's replace (RQ MOD's) */
	int32_t fn;        /* the function that holds it */
	uint8_t why;       /* RQ_WHY_* */
	int16_t lib, lfn;  /* for RQ_WHY_LIBRARY: the call */
};

/* A variable's verdict: it reaches a shown end, a name, or both. */
#define RQ_VAR_TEXT 1
#define RQ_VAR_NAME 2

struct rq_texts_walk {
	struct rq_text_site *sites;
	int nsites;
	int32_t *msg_fn;        /* per message line: the first function that shows it, or -1 */
	int nmsg;
	uint8_t *var_flags;     /* per global, then per struct member: RQ_VAR_* */
	int32_t *var_member;    /* per struct: its first member's place in var_flags */
	int shown, names;       /* the sites shown, and those a name */
	int values, flows, uneven;   /* the graph's nodes and edges, landings where the stacks differed */
};

/* Walks the code once (22 to 61 ms on Rance Quest's). The arrays are the caller's: freed by
 * rq_texts_walk_free. False when code is NULL. */
bool rq_texts_walk_code(struct ain *code, struct rq_texts_walk *out);
void rq_texts_walk_free(struct rq_texts_walk *w);

#endif /* RQ_TEXTS_WALK_H */
