/* Tests for timescaledb-oid-is-valid */

typedef unsigned int Oid;
typedef _Bool bool;
typedef struct Rel { Oid relid; } Rel;

#define InvalidOid ((Oid) 0)
#define OidIsValid(objectId) ((bool) ((objectId) != InvalidOid))
#define IS_UNSET(oid) ((oid) == InvalidOid)

int
wrong(Oid oid, Rel *rel)
{
	if (oid != InvalidOid) /* expect: timescaledb-oid-is-valid */
		return 1;
	if (oid == InvalidOid) /* expect: timescaledb-oid-is-valid */
		return 2;
	if (InvalidOid != oid) /* expect: timescaledb-oid-is-valid */
		return 3;
	if ((InvalidOid == rel->relid)) /* expect: timescaledb-oid-is-valid */
		return 4;
	return rel->relid == InvalidOid; /* expect: timescaledb-oid-is-valid */
}

int
allowed(Oid oid, Oid other, Rel *rel)
{
	if (OidIsValid(oid))
		return 1;
	if (!OidIsValid(rel->relid))
		return 2;
	if (oid == other)
		return 3;
	if (oid == 0)
		return 4;
	if (IS_UNSET(oid))
		return 5;
	oid = InvalidOid;
	return oid != other;
}
