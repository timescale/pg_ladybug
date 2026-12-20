/* Tests for timescaledb-attr-number-get-attr-offset */

typedef unsigned long Datum;
typedef _Bool bool;
typedef short AttrNumber;
typedef struct Row { Datum values[4]; bool nulls[4]; } Row;

#define AttrNumberGetAttrOffset(attNum) ((attNum) - 1)
#define LAST(arr, n) ((arr)[(n) - 1])

void
wrong(Row *row, AttrNumber attno, int i)
{
	Datum values[4];
	bool isnull[4];
	const Datum cvalues[4] = {0};

	values[attno - 1] = 0; /* expect: timescaledb-attr-number-get-attr-offset */
	isnull[attno - 1] = 0; /* expect: timescaledb-attr-number-get-attr-offset */
	values[(attno - 1)] = 0; /* expect: timescaledb-attr-number-get-attr-offset */
	values[0] = cvalues[i - 1]; /* expect: timescaledb-attr-number-get-attr-offset */
	row->values[attno - 1] = 0; /* expect: timescaledb-attr-number-get-attr-offset */
	row->nulls[attno - 1] = 1; /* expect: timescaledb-attr-number-get-attr-offset */
}

void
allowed(Row *row, Datum *pvalues, bool *pnulls, AttrNumber attno, int i)
{
	Datum values[4];
	bool isnull[4];
	int ints[4];

	values[AttrNumberGetAttrOffset(attno)] = 0;
	isnull[AttrNumberGetAttrOffset(attno)] = 0;
	values[attno] = 0;
	values[attno - 2] = 0;
	values[attno + 1] = 0;
	ints[attno - 1] = 0;
	pvalues[attno - 1] = 0;
	pnulls[attno - 1] = 0;
	values[0] = LAST(values, i);
	row->values[i] = 0;
}
