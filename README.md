## pg_ladybug
<p align="center">
  <a href="https://github.com/timescale/pgspot/blob/main/LICENSE"><img alt="License: PostgreSQL" src="https://img.shields.io/github/license/timescale/pgspot"></a>
</p>

Static C code checker for postgres API

pg_ladybug checks C code using the postgres API for problematic patterns. It is implemented as a clang-tidy plugin.

pg_ladybug checks for the following patterns:

- passing large int into Bitmapset
- missing assignment for return value of Bitmapset functions
- `postgres-active-snapshot`: committing the transaction with
  `CommitTransactionCommand` on a path where the snapshot from
  `PushActiveSnapshot` or `PushCopiedSnapshot` was not popped
- `postgres-custom-scan-rescan`: a `ReScanCustomScan` function that calls
  `ExecReScan` without calling `UpdateChangedParamSet`
- `postgres-nullable-result`: dereferencing the result of `BackendPidGetProc`,
  `BackendPidGetProcWithLock`, `try_relation_open` or `try_table_open` without
  checking it for NULL first

Checks with the `timescaledb-` prefix check TimescaleDB code:

- `timescaledb-attr-number-get-attr-offset`: indexing a `Datum` or `bool` array
  with `attno - 1` instead of `AttrNumberGetAttrOffset(attno)`
- `timescaledb-hash-create-context`: calling `hash_create` without the
  `HASH_CONTEXT` flag
- `timescaledb-heap-freetuple`: assigning the result of `heap_form_tuple` to a
  variable without freeing it, returning it, or passing it to
  `HeapTupleGetDatum`
- `timescaledb-hypertable-cache`: using a hypertable or one of its dimensions
  from the hypertable cache on a path after `ts_cache_release`
- `timescaledb-memory-context-switch-back`: saving the old memory context from
  `MemoryContextSwitchTo` in a local variable without switching back to it
- `timescaledb-namedata`: `char[NAMEDATALEN]` struct fields, `strlcpy` or
  `memcpy` with `NAMEDATALEN`, and reading the `data` member of `NameData`
  instead of using `NameStr()`
- `timescaledb-nullable-result`: dereferencing the result of
  `ts_chunk_get_osm_slice_and_lock`, or of a chunk or hypertable cache lookup
  that was asked to return NULL for a missing object, without checking it for
  NULL first
- `timescaledb-oid-is-valid`: comparing with `InvalidOid` instead of using
  `OidIsValid()`
- `timescaledb-user-switch`: switching the user outside the allowed functions,
  and reading the catalog owner outside the allowed functions
- `timescaledb-void-cast`: casting the ignored result of a function call to
  `void`, unless the function is declared with `warn_unused_result`

## Installation

```
apt-get install llvm-23 llvm-23-dev clang-23 libclang-23-dev clang-tidy-23
git clone https://github.com/timescale/pg_ladybug
cd pg_ladybug
cmake -S . -B build
make -C build
sudo make -C build install
```

## Requirements

- clang
- clang-tidy
- llvm

### Usage

Verify checks are present:
```
clang-tidy --load=/usr/local/lib/libPostgresCheck.so --checks='-*,postgres-*' --list-checks
Enabled checks:
    postgres-bitmapset
```

```
% clang-tidy --load /usr/local/lib/libPostgresCheck.so --checks='-*,postgres-*' file.c
2 warnings and 2 errors generated.
Error while processing file.c.
file.c:224:30: error: potential wrong function argument. bms_add_member called with datatype Oid [postgres-bitmapset-member]
  224 |                 uncompressed_attrs_found = bms_add_member(uncompressed_attrs_found, ladybug_test);
      |                                            ^
file.c:227:30: error: potential wrong function argument. bms_add_member called with datatype Oid [postgres-bitmapset-member]
  227 |                 uncompressed_attrs_found = bms_add_member(uncompressed_attrs_found, ladybug_test);
      |                                            ^
Suppressed 2 warnings (2 in non-user code).
Use -header-filter=.* to display errors from all non-system headers. Use -system-headers to display errors from system headers as well.
```


## Tests

Each check has a test file in `test/` with the name of the check. A line that
the check must report ends with a comment `expect: <check name>`. Run the tests
with:

```
ctest --test-dir build --output-on-failure
```
