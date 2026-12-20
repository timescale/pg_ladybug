/* Tests for timescaledb-heap-freetuple */

typedef unsigned long Datum;
typedef _Bool bool;
typedef struct HeapTupleData HeapTupleData;
typedef HeapTupleData *HeapTuple;
typedef struct TupleDescData *TupleDesc;
typedef struct State { HeapTuple tuple; } State;

HeapTuple heap_form_tuple(TupleDesc desc, const Datum *values, const bool *isnull);
void heap_freetuple(HeapTuple tuple);
static inline Datum HeapTupleGetDatum(const HeapTupleData *tuple) { return (Datum) tuple; }
void use(HeapTuple tuple);

static HeapTuple global_tuple;

void
freed(TupleDesc desc, Datum *values, bool *nulls, int flag)
{
	HeapTuple tuple;

	tuple = heap_form_tuple(desc, values, nulls);
	use(tuple);
	if (flag)
	{
		heap_freetuple(tuple);
		return;
	}
	heap_freetuple((tuple));
}

HeapTuple
returned(TupleDesc desc, Datum *values, bool *nulls)
{
	HeapTuple tuple;

	tuple = heap_form_tuple(desc, values, nulls);
	return tuple;
}

Datum
as_datum(TupleDesc desc, Datum *values, bool *nulls)
{
	HeapTuple tuple;

	tuple = heap_form_tuple(desc, values, nulls);
	return HeapTupleGetDatum(tuple);
}

void
not_checked(TupleDesc desc, Datum *values, bool *nulls, State *state)
{
	HeapTuple declared = heap_form_tuple(desc, values, nulls);

	use(declared);
	state->tuple = heap_form_tuple(desc, values, nulls);
}

void
missing(TupleDesc desc, Datum *values, bool *nulls)
{
	HeapTuple tuple;
	HeapTuple other;

	tuple = heap_form_tuple(desc, values, nulls); /* expect: timescaledb-heap-freetuple */
	use(tuple);

	other = heap_form_tuple(desc, values, nulls);
	use(other);
	tuple = heap_form_tuple(desc, values, nulls); /* expect: timescaledb-heap-freetuple */
	heap_freetuple(other);

	global_tuple = heap_form_tuple(desc, values, nulls); /* expect: timescaledb-heap-freetuple */
}

void
freed_before(TupleDesc desc, Datum *values, bool *nulls, HeapTuple tuple)
{
	heap_freetuple(tuple);
	tuple = heap_form_tuple(desc, values, nulls); /* expect: timescaledb-heap-freetuple */
	use(tuple);
}
