/* Tests for timescaledb-user-switch */

typedef unsigned int Oid;
typedef struct CatalogDatabaseInfo { Oid owner_uid; } CatalogDatabaseInfo;
typedef struct OtherInfo { Oid owner_uid; } OtherInfo;

void SetUserIdAndSecContext(Oid userid, int sec_context);

void
ts_security_context_enter(Oid userid)
{
	SetUserIdAndSecContext(userid, 0);
}

void
ts_security_context_exit(Oid userid)
{
	SetUserIdAndSecContext(userid, 0);
}

Oid
ts_relation_define(CatalogDatabaseInfo *info)
{
	return info->owner_uid;
}

void
catalog_database_info_init(CatalogDatabaseInfo *info)
{
	info->owner_uid = 10;
}

Oid
other_struct(OtherInfo *info)
{
	return info->owner_uid;
}

void
switch_user(Oid userid)
{
	SetUserIdAndSecContext(userid, 0); /* expect: timescaledb-user-switch */
}

Oid
read_owner(CatalogDatabaseInfo *info)
{
	return info->owner_uid; /* expect: timescaledb-user-switch */
}
