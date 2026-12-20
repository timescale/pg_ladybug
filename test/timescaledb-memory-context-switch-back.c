/* Tests for timescaledb-memory-context-switch-back */

typedef struct MemoryContextData *MemoryContext;
typedef struct State { MemoryContext oldctx; } State;

MemoryContext MemoryContextSwitchTo(MemoryContext context);
void work(void);

static MemoryContext global_old;

void
switched_back(MemoryContext ctx, int flag)
{
	MemoryContext old = MemoryContextSwitchTo(ctx);
	work();
	MemoryContextSwitchTo(old);

	MemoryContext old2;
	old2 = MemoryContextSwitchTo(ctx);
	if (flag)
	{
		MemoryContextSwitchTo(old2);
		return;
	}
	MemoryContextSwitchTo(old2);

	old = MemoryContextSwitchTo(ctx);
	work();
	(void) MemoryContextSwitchTo((old));
}

void
not_local(MemoryContext ctx, State *state)
{
	global_old = MemoryContextSwitchTo(ctx);
	state->oldctx = MemoryContextSwitchTo(ctx);
}

void
missing(MemoryContext ctx, MemoryContext other)
{
	MemoryContext old = MemoryContextSwitchTo(ctx); /* expect: timescaledb-memory-context-switch-back */
	work();

	MemoryContext old2;
	old2 = MemoryContextSwitchTo(ctx); /* expect: timescaledb-memory-context-switch-back */
	MemoryContextSwitchTo(other);
}

void
switched_back_before(MemoryContext ctx)
{
	MemoryContext old = ctx;
	MemoryContextSwitchTo(old);
	old = MemoryContextSwitchTo(ctx); /* expect: timescaledb-memory-context-switch-back */
	work();
}

MemoryContext
returned(MemoryContext ctx)
{
	MemoryContext old = MemoryContextSwitchTo(ctx); /* expect: timescaledb-memory-context-switch-back */
	return old;
}
