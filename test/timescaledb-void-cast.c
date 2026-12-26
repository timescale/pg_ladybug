/* Tests for timescaledb-void-cast */

#define IGNORE_RESULT(call) ((void) (call))

extern int plain(int arg);
extern int must_use(int arg) __attribute__((warn_unused_result));
extern void no_result(int arg);

typedef int (*callback)(int arg);

void
wrong(int arg, callback cb)
{
	(void) plain(arg); /* expect: timescaledb-void-cast */
	(void) (plain(arg)); /* expect: timescaledb-void-cast */
	(void) no_result(arg); /* expect: timescaledb-void-cast */
	(void) cb(arg); /* expect: timescaledb-void-cast */
	if (arg)
		(void) plain(arg); /* expect: timescaledb-void-cast */
}

void
allowed(int arg, int unused)
{
	(void) unused;
	(void) must_use(arg);
	(void) (arg + 1);
	IGNORE_RESULT(plain(arg));
	plain(arg);
	no_result(arg);
}
