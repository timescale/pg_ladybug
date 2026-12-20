/* Tests for timescaledb-hash-create-context */

typedef _Bool bool;
typedef struct HTAB HTAB;
typedef struct HASHCTL { int keysize; } HASHCTL;
typedef struct Cache { HTAB *htab; HASHCTL hctl; int flags; } Cache;

#define HASH_ELEM 0x0010
#define HASH_BLOBS 0x0020
#define HASH_CONTEXT 0x0400

HTAB *hash_create(const char *tabname, long nelem, const HASHCTL *info, int flags);
void ExceptionalCondition(const char *condition);

/* Assert without assertion checks */
#define Assert(condition) ((void) 1)

void
constant_flags(HASHCTL *ctl)
{
	HTAB *h;

	h = hash_create("a", 16, ctl, HASH_ELEM | HASH_BLOBS); /* expect: timescaledb-hash-create-context */
	h = hash_create("b", 16, ctl, HASH_ELEM); /* expect: timescaledb-hash-create-context */
	h = hash_create("c", 16, ctl, HASH_ELEM | HASH_CONTEXT);
	h = hash_create("d", 16, ctl, HASH_CONTEXT | HASH_ELEM | HASH_BLOBS);
	h = hash_create("e", 16, ctl, HASH_ELEM | HASH_BLOBS | HASH_CONTEXT);
	h = hash_create("f", 16, ctl, (HASH_ELEM | HASH_CONTEXT));
	HTAB *g = hash_create("g", 16, ctl, HASH_ELEM); /* expect: timescaledb-hash-create-context */
	HTAB *k = hash_create("k", 16, ctl, HASH_ELEM | HASH_CONTEXT);
}

void
variable_flags(Cache *cache, int flags)
{
	HTAB *h;

	Assert(cache->flags & HASH_CONTEXT);
	cache->htab = hash_create("a", 16, &cache->hctl, cache->flags);

	Assert(flags & HASH_CONTEXT);
	h = hash_create("b", 16, &cache->hctl, flags);

	h = hash_create("c", 16, &cache->hctl, flags); /* expect: timescaledb-hash-create-context */

	Assert(flags & HASH_ELEM);
	h = hash_create("d", 16, &cache->hctl, flags); /* expect: timescaledb-hash-create-context */

	Assert(cache->flags & HASH_CONTEXT);
	h = hash_create("e", 16, &cache->hctl, flags); /* expect: timescaledb-hash-create-context */

	Assert(HASH_CONTEXT & flags);
	h = hash_create("g", 16, &cache->hctl, flags);

	Assert((flags) & HASH_CONTEXT);
	h = hash_create("h", 16, &cache->hctl, flags); /* expect: timescaledb-hash-create-context */

	Assert(flags & HASH_CONTEXT);
	h = 0;
	h = hash_create("f", 16, &cache->hctl, flags); /* expect: timescaledb-hash-create-context */
}

#undef Assert
/* Assert with assertion checks */
#define Assert(condition) \
	do { if (!(condition)) ExceptionalCondition(#condition); } while (0)

void
variable_flags_asserts(Cache *cache, int flags)
{
	HTAB *h;

	Assert(flags & HASH_CONTEXT);
	h = hash_create("a", 16, &cache->hctl, flags);

	Assert(flags & HASH_ELEM);
	h = hash_create("b", 16, &cache->hctl, flags); /* expect: timescaledb-hash-create-context */
}
