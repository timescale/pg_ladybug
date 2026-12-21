/* Tests for postgres-nullable-result */

typedef unsigned int Oid;
typedef struct Latch { int is_set; } Latch;
typedef struct PGPROC { Latch procLatch; int pid; } PGPROC;
typedef struct FormData_pg_class { char relkind; } FormData_pg_class;
typedef struct RelationData { Oid rd_id; FormData_pg_class *rd_rel; } RelationData;
typedef RelationData *Relation;

#define AccessShareLock 1
#define RelationGetRelid(relation) ((relation)->rd_id)
#define Assert(condition) \
	do \
	{ \
		if (!(condition)) \
			ExceptionalCondition(#condition, __FILE__, __LINE__); \
	} while (0)

void ExceptionalCondition(const char *cond, const char *file, int line) __attribute__((noreturn));
PGPROC *BackendPidGetProc(int pid);
PGPROC *BackendPidGetProcWithLock(int pid);
Relation try_table_open(Oid relid, int lockmode);
Relation try_relation_open(Oid relid, int lockmode);
void table_close(Relation rel, int lockmode);
void SetLatch(Latch *latch);

void
backend_unchecked(int pid)
{
	SetLatch(&BackendPidGetProc(pid)->procLatch); /* expect: postgres-nullable-result */
}

int
backend_with_lock_unchecked(int pid)
{
	PGPROC *proc = BackendPidGetProcWithLock(pid);

	return proc->pid; /* expect: postgres-nullable-result */
}

void
backend_checked(int pid)
{
	PGPROC *proc = BackendPidGetProc(pid);

	if (proc != 0)
		SetLatch(&proc->procLatch);
}

void
backend_assert_only(int pid)
{
	PGPROC *proc = BackendPidGetProc(pid);

	Assert(proc != 0);
	SetLatch(&proc->procLatch); /* expect: postgres-nullable-result */
}

Oid
table_unchecked(Oid relid)
{
	Relation rel = try_table_open(relid, AccessShareLock);

	return RelationGetRelid(rel); /* expect: postgres-nullable-result */
}

char
relation_unchecked(Oid relid)
{
	return try_relation_open(relid, AccessShareLock)->rd_rel->relkind; /* expect: postgres-nullable-result */
}

char
table_checked(Oid relid)
{
	Relation rel = try_table_open(relid, AccessShareLock);
	char relkind;

	if (rel == 0)
		return 0;
	relkind = rel->rd_rel->relkind;
	table_close(rel, AccessShareLock);
	return relkind;
}

void
table_passed_to_function(Oid relid)
{
	table_close(try_table_open(relid, AccessShareLock), AccessShareLock);
}
