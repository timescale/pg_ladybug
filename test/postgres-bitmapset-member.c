/* Tests for postgres-bitmapset-member */

typedef short int16;
typedef unsigned short uint16;
typedef int int32;
typedef unsigned int uint32;
typedef unsigned long uint64;
typedef unsigned int Oid;
typedef unsigned int Index;
typedef int16 AttrNumber;
typedef enum CommandTag { CMDTAG_SELECT } CommandTag;
typedef enum CompareType { COMPARE_LT } CompareType;
typedef struct Bitmapset Bitmapset;

Bitmapset *bms_add_member(Bitmapset *a, int x);
Bitmapset *bms_del_member(Bitmapset *a, int x);
Bitmapset *bms_add_range(Bitmapset *a, int lower, int upper);
Bitmapset *bms_make_singleton(int x);

Bitmapset *
allowed(Bitmapset *a, int i, int32 i32, int16 i16, uint16 u16, AttrNumber attno,
		Index idx, CommandTag tag, CompareType cmp, uint64 hash, int mod, int32 mod32)
{
	a = bms_add_member(a, i);
	a = bms_add_member(a, i32);
	a = bms_add_member(a, i16);
	a = bms_add_member(a, u16);
	a = bms_add_member(a, attno);
	a = bms_add_member(a, idx);
	a = bms_add_member(a, tag);
	a = bms_add_member(a, cmp);
	a = bms_del_member(a, attno);
	a = bms_add_range(a, attno, idx);
	a = bms_make_singleton(hash % mod);
	a = bms_add_member(a, (hash % mod32));
	return a;
}

Bitmapset *
wrong(Bitmapset *a, Oid oid, uint32 u32, uint64 u64, uint64 hash, uint32 umod, uint64 bigmod)
{
	a = bms_add_member(a, oid); /* expect: postgres-bitmapset-member */
	a = bms_del_member(a, oid); /* expect: postgres-bitmapset-member */
	a = bms_make_singleton(oid); /* expect: postgres-bitmapset-member */
	a = bms_add_member(a, u32); /* expect: postgres-bitmapset-member */
	a = bms_add_member(a, u64); /* expect: postgres-bitmapset-member */
	a = bms_add_range(a, 1, oid); /* expect: postgres-bitmapset-member */
	a = bms_add_member(a, hash % umod); /* expect: postgres-bitmapset-member */
	a = bms_add_member(a, hash % bigmod); /* expect: postgres-bitmapset-member */
	return a;
}
