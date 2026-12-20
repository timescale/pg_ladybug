/* Tests for postgres-bitmapset-return */

typedef struct Bitmapset Bitmapset;

Bitmapset *bms_add_member(Bitmapset *a, int x);
Bitmapset *bms_add_members(Bitmapset *a, const Bitmapset *b);
Bitmapset *bms_add_range(Bitmapset *a, int lower, int upper);
Bitmapset *bms_del_member(Bitmapset *a, int x);
Bitmapset *bms_del_members(Bitmapset *a, const Bitmapset *b);
Bitmapset *bms_difference(const Bitmapset *a, const Bitmapset *b);
Bitmapset *bms_intersect(const Bitmapset *a, const Bitmapset *b);
Bitmapset *bms_int_members(Bitmapset *a, const Bitmapset *b);
Bitmapset *bms_join(Bitmapset *a, Bitmapset *b);
Bitmapset *bms_make_singleton(int x);
Bitmapset *bms_union(const Bitmapset *a, const Bitmapset *b);
int bms_num_members(const Bitmapset *a);
void use(Bitmapset *a);

void
unused(Bitmapset *a, Bitmapset *b)
{
	bms_add_member(a, 1); /* expect: postgres-bitmapset-return */
	bms_add_members(a, b); /* expect: postgres-bitmapset-return */
	bms_add_range(a, 1, 2); /* expect: postgres-bitmapset-return */
	bms_del_member(a, 1); /* expect: postgres-bitmapset-return */
	bms_del_members(a, b); /* expect: postgres-bitmapset-return */
	bms_difference(a, b); /* expect: postgres-bitmapset-return */
	bms_intersect(a, b); /* expect: postgres-bitmapset-return */
	bms_int_members(a, b); /* expect: postgres-bitmapset-return */
	bms_join(a, b); /* expect: postgres-bitmapset-return */
	bms_make_singleton(1); /* expect: postgres-bitmapset-return */
	bms_union(a, b); /* expect: postgres-bitmapset-return */
	(void) bms_add_member(a, 1); /* expect: postgres-bitmapset-return */
}

Bitmapset *
used(Bitmapset *a, Bitmapset *b, int flag)
{
	Bitmapset *c = bms_union(a, b);

	a = bms_add_member(a, 1);
	use(bms_del_member(a, 2));
	c = flag ? bms_join(a, b) : c;
	bms_num_members(a);
	return bms_add_range(c, 1, 2);
}
