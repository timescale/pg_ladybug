/* Tests for timescaledb-nullable-result */

typedef unsigned int Oid;
typedef struct Cache Cache;
typedef struct Hypertable { int id; } Hypertable;
typedef struct Chunk { int id; } Chunk;
typedef struct DimensionSlice { long range_start; } DimensionSlice;

#define ERROR 21
#define ereport(elevel, ...) \
	do \
	{ \
		if (errstart(elevel, 0)) \
			__VA_ARGS__, errfinish(0); \
		if (__builtin_constant_p(elevel) && (elevel) >= ERROR) \
			__builtin_unreachable(); \
	} while (0)
#define Assert(condition) \
	do \
	{ \
		if (!(condition)) \
			ExceptionalCondition(#condition, __FILE__, __LINE__); \
	} while (0)
#define Ensure(cond, msg) \
	do \
	{ \
		if (!(cond)) \
			ereport(ERROR, errmsg(msg)); \
	} while (0)
#define CACHE_FLAG_NONE 0
#define CACHE_FLAG_MISSING_OK 1
#define CACHE_FLAG_NOCREATE 2
#define CACHE_FLAG_CHECK (CACHE_FLAG_MISSING_OK | CACHE_FLAG_NOCREATE)

int errstart(int elevel, const char *domain);
void errfinish(int dummy);
int errmsg(const char *fmt, ...);
void ExceptionalCondition(const char *cond, const char *file, int line) __attribute__((noreturn));

DimensionSlice *ts_chunk_get_osm_slice_and_lock(int osm_chunk_id, int time_dim_id, int tuplockmode,
												int tablelockmode);
Chunk *ts_chunk_get_by_id(int id, _Bool fail_if_not_found);
Chunk *ts_chunk_get_by_relid(Oid relid, _Bool fail_if_not_found);
Hypertable *ts_hypertable_cache_get_entry(Cache *cache, Oid relid, unsigned int flags);
Hypertable *ts_hypertable_cache_get_cache_and_entry(Oid relid, unsigned int flags, Cache **cache);
void use_chunk(Chunk *chunk);
void lookup_again(Chunk **chunk);

long
osm_slice_unchecked(int osm_chunk_id, int time_dim_id)
{
	DimensionSlice *slice = ts_chunk_get_osm_slice_and_lock(osm_chunk_id, time_dim_id, 0, 0);

	return slice->range_start; /* expect: timescaledb-nullable-result */
}

long
osm_slice_checked(int osm_chunk_id, int time_dim_id)
{
	DimensionSlice *slice = ts_chunk_get_osm_slice_and_lock(osm_chunk_id, time_dim_id, 0, 0);

	if (!slice)
		ereport(ERROR, errmsg("could not find time dimension slice"));
	return slice->range_start;
}

int
unchecked(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	return chunk->id; /* expect: timescaledb-nullable-result */
}

int
assigned_unchecked(Oid relid)
{
	Chunk *chunk;

	chunk = ts_chunk_get_by_relid(relid, 0);
	return chunk->id; /* expect: timescaledb-nullable-result */
}

int
direct_use(int id)
{
	return ts_chunk_get_by_id(id, 0)->id; /* expect: timescaledb-nullable-result */
}

int
dereferenced(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	return (*chunk).id; /* expect: timescaledb-nullable-result */
}

int
cache_missing_ok(Cache *cache, Oid relid)
{
	Hypertable *ht = ts_hypertable_cache_get_entry(cache, relid, CACHE_FLAG_MISSING_OK);

	return ht->id; /* expect: timescaledb-nullable-result */
}

int
cache_check_flags(Oid relid)
{
	Cache *cache;
	Hypertable *ht = ts_hypertable_cache_get_cache_and_entry(relid, CACHE_FLAG_CHECK, &cache);

	return ht->id; /* expect: timescaledb-nullable-result */
}

int
reported_once(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);
	int result = chunk->id; /* expect: timescaledb-nullable-result */

	return result + chunk->id;
}

int
assert_only(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	Assert(chunk != 0);
	return chunk->id; /* expect: timescaledb-nullable-result */
}

int
used_before_check(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);
	int result = chunk->id; /* expect: timescaledb-nullable-result */

	if (chunk == 0)
		return 0;
	return result;
}

int
unchecked_on_one_path(int id, int flag)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	if (flag && chunk == 0)
		return 0;
	return chunk->id; /* expect: timescaledb-nullable-result */
}

int
must_exist(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 1);

	return chunk->id;
}

int
cache_must_exist(Cache *cache, Oid relid)
{
	Hypertable *ht = ts_hypertable_cache_get_entry(cache, relid, CACHE_FLAG_NONE);

	return ht->id;
}

int
cache_no_create(Cache *cache, Oid relid)
{
	Hypertable *ht = ts_hypertable_cache_get_entry(cache, relid, CACHE_FLAG_NOCREATE);

	return ht->id;
}

int
unknown_flag(int id, _Bool fail_if_not_found)
{
	Chunk *chunk = ts_chunk_get_by_id(id, fail_if_not_found);

	return chunk->id;
}

int
checked(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	if (chunk == 0)
		return 0;
	return chunk->id;
}

int
checked_with_ensure(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	Ensure(chunk, "chunk not found");
	return chunk->id;
}

int
checked_in_condition(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	return chunk && chunk->id;
}

int
checked_in_ternary(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	return chunk ? chunk->id : 0;
}

int
checked_in_loop(int first, int last)
{
	int sum = 0;

	for (int id = first; id < last; id++)
	{
		Chunk *chunk = ts_chunk_get_by_id(id, 0);

		if (chunk == 0)
			continue;
		sum += chunk->id;
	}
	return sum;
}

int
used_in_assert(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	Assert(chunk->id > 0);
	return 0;
}

void
passed_to_function(int id)
{
	use_chunk(ts_chunk_get_by_id(id, 0));
}

int
reassigned(int id, Chunk *other)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	chunk = other;
	return chunk->id;
}

int
address_taken(int id)
{
	Chunk *chunk = ts_chunk_get_by_id(id, 0);

	lookup_again(&chunk);
	return chunk->id;
}
