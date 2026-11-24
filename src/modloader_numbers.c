/* Copyright (C) 2026 Rance Quest modding fork
 *
 * A mod's templates found by number and by text id (loader 2.71.0). The characters' and the
 * items' tables keep one each, so a lookup is a probe or two instead of a walk of up to 1024
 * templates, and a text id finds the number its template took (a number the mod picked with
 * `no`, or the FNV-1a hash), hashing only an id no template has.
 */

#ifdef RQ_MODLOADER

#include <string.h>

#include "modloader_priv.h"

uint32_t rq_fnv1a(const char *s)
{
	uint32_t h = 2166136261u;
	for (; *s; s++) {
		h ^= (uint8_t)*s;
		h *= 16777619u;
	}
	return h;
}

int rq_id_hash_no(const char *id)
{
	return RQ_NO_MIN + (int)(rq_fnv1a(id) % (uint32_t)(RQ_NO_MAX - RQ_NO_MIN + 1));
}

int rq_numbers_by_no(const struct rq_numbers *x, int no)
{
	if (no < RQ_NO_MIN || no > RQ_NO_MAX)
		return -1;
	return x->by_no[no - RQ_NO_MIN] - 1;
}

int rq_numbers_by_id(const struct rq_numbers *x, const char *id, const char *(*id_at)(int index))
{
	uint32_t i = rq_fnv1a(id) & (RQ_IDS_SLOTS - 1);
	int n;

	for (n = 0; n < RQ_IDS_SLOTS; n++, i = (i + 1) & (RQ_IDS_SLOTS - 1)) {
		int at = x->by_id[i] - 1;
		if (at < 0)
			return -1;
		if (!strcmp(id_at(at), id))
			return at;
	}
	return -1;
}

void rq_numbers_add(struct rq_numbers *x, int index, const char *id, int no)
{
	uint32_t i = rq_fnv1a(id) & (RQ_IDS_SLOTS - 1);

	while (x->by_id[i])
		i = (i + 1) & (RQ_IDS_SLOTS - 1);
	x->by_id[i] = (short)(index + 1);
	if (no >= RQ_NO_MIN && no <= RQ_NO_MAX)
		x->by_no[no - RQ_NO_MIN] = (short)(index + 1);
}

void rq_numbers_move(struct rq_numbers *x, int index, int old_no, int no)
{
	if (old_no >= RQ_NO_MIN && old_no <= RQ_NO_MAX && x->by_no[old_no - RQ_NO_MIN] == index + 1)
		x->by_no[old_no - RQ_NO_MIN] = 0;
	if (no >= RQ_NO_MIN && no <= RQ_NO_MAX)
		x->by_no[no - RQ_NO_MIN] = (short)(index + 1);
}

#endif
