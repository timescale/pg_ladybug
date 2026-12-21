/* Tests for postgres-active-snapshot */

typedef struct SnapshotData *Snapshot;

void PushActiveSnapshot(Snapshot snapshot);
void PushCopiedSnapshot(Snapshot snapshot);
void PopActiveSnapshot(void);
_Bool ActiveSnapshotSet(void);
Snapshot GetTransactionSnapshot(void);
void StartTransactionCommand(void);
void CommitTransactionCommand(void);
void AbortCurrentTransaction(void);
_Bool job_exists(int id);
void run_job(int id);

void
popped(int id)
{
	StartTransactionCommand();
	PushActiveSnapshot(GetTransactionSnapshot());
	run_job(id);
	PopActiveSnapshot();
	CommitTransactionCommand();
}

void
not_popped(int id)
{
	StartTransactionCommand();
	PushActiveSnapshot(GetTransactionSnapshot());
	run_job(id);
	CommitTransactionCommand(); /* expect: postgres-active-snapshot */
}

void
early_exit_not_popped(int id)
{
	StartTransactionCommand();
	PushActiveSnapshot(GetTransactionSnapshot());
	if (!job_exists(id))
	{
		CommitTransactionCommand(); /* expect: postgres-active-snapshot */
		return;
	}
	run_job(id);
	PopActiveSnapshot();
	CommitTransactionCommand();
}

void
early_exit_popped(int id)
{
	StartTransactionCommand();
	PushActiveSnapshot(GetTransactionSnapshot());
	if (!job_exists(id))
	{
		PopActiveSnapshot();
		CommitTransactionCommand();
		return;
	}
	run_job(id);
	PopActiveSnapshot();
	CommitTransactionCommand();
}

void
copied_not_popped(int id)
{
	StartTransactionCommand();
	PushCopiedSnapshot(GetTransactionSnapshot());
	run_job(id);
	CommitTransactionCommand(); /* expect: postgres-active-snapshot */
}

void
popped_on_one_branch(int id, int flag)
{
	StartTransactionCommand();
	PushActiveSnapshot(GetTransactionSnapshot());
	if (flag)
		PopActiveSnapshot();
	CommitTransactionCommand(); /* expect: postgres-active-snapshot */
}

void
popped_if_set(int id)
{
	StartTransactionCommand();
	PushActiveSnapshot(GetTransactionSnapshot());
	run_job(id);
	if (ActiveSnapshotSet())
		PopActiveSnapshot();
	CommitTransactionCommand();
}

void
loop_popped(int n)
{
	for (int i = 0; i < n; i++)
	{
		StartTransactionCommand();
		PushActiveSnapshot(GetTransactionSnapshot());
		run_job(i);
		PopActiveSnapshot();
		CommitTransactionCommand();
	}
}

void
returned_without_pop(int id)
{
	PushActiveSnapshot(GetTransactionSnapshot());
	run_job(id);
}

void
aborted(int id)
{
	StartTransactionCommand();
	PushActiveSnapshot(GetTransactionSnapshot());
	run_job(id);
	AbortCurrentTransaction();
}

void
commit_before_push(int id)
{
	StartTransactionCommand();
	CommitTransactionCommand();
	StartTransactionCommand();
	PushActiveSnapshot(GetTransactionSnapshot());
	run_job(id);
	PopActiveSnapshot();
	CommitTransactionCommand();
}

void
popped_with_flag(int id)
{
	_Bool snapshot_set = 0;

	StartTransactionCommand();
	if (!ActiveSnapshotSet())
	{
		PushActiveSnapshot(GetTransactionSnapshot());
		snapshot_set = 1;
	}
	run_job(id);
	if (snapshot_set)
		PopActiveSnapshot();
	CommitTransactionCommand();
}

void
condition_on_other_variable(int id, int flag)
{
	StartTransactionCommand();
	PushActiveSnapshot(GetTransactionSnapshot());
	if (flag)
		PopActiveSnapshot();
	CommitTransactionCommand(); /* expect: postgres-active-snapshot */
}
