/* Tests for timescaledb-hypertable-cache */

typedef unsigned int Oid;
typedef unsigned long Datum;
typedef struct Cache Cache;
typedef struct Hyperspace Hyperspace;
typedef struct Dimension Dimension;
typedef struct Hypertable { int id; Hyperspace *space; } Hypertable;

#define ERROR 21
#define ereport(elevel, ...) \
	do \
	{ \
		if (errstart(elevel, 0)) \
			__VA_ARGS__, errfinish(0); \
		if (__builtin_constant_p(elevel) && (elevel) >= ERROR) \
			__builtin_unreachable(); \
	} while (0)

int errstart(int elevel, const char *domain);
void errfinish(int dummy);
int errmsg(const char *fmt);
void aclcheck_error(int aclerr, int objtype, const char *objectname);

Cache *ts_hypertable_cache_pin(void);
int ts_cache_release(Cache **cache);
Hypertable *ts_hypertable_cache_get_entry(Cache *cache, Oid relid, unsigned int flags);
Hypertable *ts_hypertable_cache_get_cache_and_entry(Oid relid, unsigned int flags, Cache **cache);
Hypertable *ts_hypertable_cache_get_entry_by_id(Cache *cache, int id);
const Dimension *ts_hyperspace_get_dimension(const Hyperspace *hs, int type, int n);
const Dimension *get_open_dimension_for_hypertable(const Hypertable *ht, int fail_if_not_found);
const Dimension *cagg_hypertable_dim_supported(void *ht_rte, Hypertable *ht, void *msg, void *detail,
											   void *hint, int for_rewrites);
void use(Hypertable *ht);
void use_dim(const Dimension *dim);

void
released_last(Oid relid)
{
	Cache *hcache = ts_hypertable_cache_pin();
	Hypertable *ht = ts_hypertable_cache_get_entry(hcache, relid, 0);

	use(ht);
	ts_cache_release(&hcache);
}

void
early_exit(Oid relid, int flag)
{
	Cache *hcache = ts_hypertable_cache_pin();
	Hypertable *ht = ts_hypertable_cache_get_entry(hcache, relid, 0);

	if (ht == 0)
	{
		ts_cache_release(&hcache);
		ereport(ERROR, errmsg("not a hypertable"));
	}
	if (flag)
	{
		ts_cache_release(&hcache);
		return;
	}
	if (flag > 1)
	{
		ts_cache_release(&hcache);
		aclcheck_error(1, 2, "name");
	}
	use(ht);
	ts_cache_release(&hcache);
}

void
other_branch(Oid relid, int flag)
{
	Cache *hcache = ts_hypertable_cache_pin();
	Hypertable *ht = ts_hypertable_cache_get_entry(hcache, relid, 0);

	if (flag)
		ts_cache_release(&hcache);
	else
	{
		use(ht);
		ts_cache_release(&hcache);
	}
}

void
reassigned(Oid relid, int id)
{
	Cache *hcache;
	Hypertable *ht;

	for (int i = 0; i < id; i++)
	{
		hcache = ts_hypertable_cache_pin();
		ht = ts_hypertable_cache_get_entry_by_id(hcache, i);
		use(ht);
		ts_cache_release(&hcache);
	}

	hcache = ts_hypertable_cache_pin();
	ht = ts_hypertable_cache_get_entry(hcache, relid, 0);
	ts_cache_release(&hcache);
	hcache = ts_hypertable_cache_pin();
	ht = ts_hypertable_cache_get_entry(hcache, relid, 0);
	use(ht);
	ts_cache_release(&hcache);
}

void
used_after(Oid relid, int flag)
{
	Cache *hcache = ts_hypertable_cache_pin();
	Hypertable *ht = ts_hypertable_cache_get_entry(hcache, relid, 0);

	ts_cache_release(&hcache);
	if (flag)
		use(ht); /* expect: timescaledb-hypertable-cache */
}

int
returned_after(Oid relid)
{
	Cache *hcache;
	Hypertable *ht = ts_hypertable_cache_get_cache_and_entry(relid, 0, &hcache);

	ts_cache_release(&hcache);
	return ht->id; /* expect: timescaledb-hypertable-cache */
}

void
dimension_after(Oid relid)
{
	Cache *hcache = ts_hypertable_cache_pin();
	Hypertable *ht = ts_hypertable_cache_get_entry(hcache, relid, 0);
	const Dimension *dim = ts_hyperspace_get_dimension(ht->space, 0, 0);

	ts_cache_release(&hcache);
	use_dim(dim); /* expect: timescaledb-hypertable-cache */
}

void
loop_after(Oid relid, int n)
{
	Cache *hcache = ts_hypertable_cache_pin();
	Hypertable *ht = ts_hypertable_cache_get_entry(hcache, relid, 0);

	for (int i = 0; i < n; i++)
	{
		use(ht); /* expect: timescaledb-hypertable-cache */
		ts_cache_release(&hcache);
		hcache = ts_hypertable_cache_pin();
	}
	ts_cache_release(&hcache);
}

void
open_dimension_after(Oid relid)
{
	Cache *hcache = ts_hypertable_cache_pin();
	Hypertable *ht = ts_hypertable_cache_get_entry(hcache, relid, 0);
	const Dimension *dim = get_open_dimension_for_hypertable(ht, 1);

	ts_cache_release(&hcache);
	use_dim(dim); /* expect: timescaledb-hypertable-cache */
}

void
cagg_dimension_after(Oid relid)
{
	Cache *hcache = ts_hypertable_cache_pin();
	Hypertable *ht = ts_hypertable_cache_get_entry(hcache, relid, 0);
	const Dimension *dim;

	dim = cagg_hypertable_dim_supported(0, ht, 0, 0, 0, 0);
	ts_cache_release(&hcache);
	use_dim(dim); /* expect: timescaledb-hypertable-cache */
}
