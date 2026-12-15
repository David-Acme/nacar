# 0030. The `sqlite` plugin: one writer, readers, and `watch`

Status: Proposed, 2026-12-15. Draft from proposal §7.1, §7.2, §7.5, §17.3, §17.4, §17.5, §19.1, §23 and Appendix A, and from SQLite's own documentation. The owner accepts or changes it. Numbering: proposal Appendix C calls this topic 0022; this repository numbers it 0030 in writing order. The plugin rules are in [0029](0029-plugins-by-flag.md).

## Context

Proposal §17.4 lists the `sqlite` plugin as "base de datos local, sin bloquear la UI", with SQLite vendored (public domain) and the project's own wrapper. §17.5 describes the design in detail. The proposal says the design inherits the lessons of Argus's `packages/lib/sqlite`, which is not in this repository.

The repository has no SQLite code. `plugins/` does not exist.

Licence. §23 lists SQLite as public domain. The SPDX identifier for SQLite's dedication is `blessing`, named "SQLite Blessing". Its text disclaims copyright and offers a blessing instead of a legal notice (ScanCode LicenseDB, `blessing`, and the SPDX list at https://spdx.org/licenses/). The proposal uses the same identifier in `plugin.toml` (§17.3).

Facts from SQLite's documentation that bear on the design:

- Multi-thread mode. A connection can be used by several threads only if no two threads use it at the same time. `SQLITE_OPEN_NOMUTEX` puts one connection in this mode (https://www.sqlite.org/threadsafe.html).
- WAL. "WAL does not work over a network filesystem" (https://www.sqlite.org/wal.html). A reader that holds a read transaction keeps a checkpoint from completing its reset of the WAL file (same page).
- WAL with `synchronous=NORMAL`. Transactions are not durable across a power failure, and may roll back (same page, the section on this setting).
- Update hook. The hook is registered with one connection. It reports inserts, updates and deletes of rows in rowid tables, and it is not invoked for WITHOUT ROWID tables. Its callback "must not do anything that will modify the database connection that invoked the update hook" (https://www.sqlite.org/c3ref/update_hook.html). The official page does not say whether changes made through other connections reach the hook. A SQLite forum reply says they do not. That is not an official statement.
- `PRAGMA data_version`. It changes when another connection commits. Its value is local to each connection (https://www.sqlite.org/pragma.html#pragma_data_version).

Alternatives the proposal discusses (§17.5): SQLiteCpp (MIT), which the proposal rejects because its statement RAII is small compared with threads, async and `watch`. sqlite_orm, which the proposal rejects because it is AGPL unless paid, and §23 excludes AGPL.

## Decision

1. Packaging. SQLite is vendored in the plugin. Its licence is public domain, declared as `license = "blessing"` in `plugin.toml` (§17.3). Platforms are Windows, macOS, Linux, Android and iOS (§17.3).
2. Threads. One writer thread owns one connection. Each reader owns its own connection (§17.5). Every connection is opened with `SQLITE_OPEN_NOMUTEX`. The wrapper keeps each connection on one thread at a time. That is the rule the proposal states (§17.5) and SQLite's multi-thread mode requires.
3. Journal. The journal mode is WAL (§17.5). Readers and the writer do not block each other, and there is one writer (§17.5). The database must be on a local filesystem. A network filesystem is not supported (SQLite, WAL page).
4. Pragmas. Each connection sets `journal_mode=WAL`, `synchronous=NORMAL`, `busy_timeout`, `foreign_keys=ON`, `temp_store=MEMORY`, a bounded `mmap_size`, and a periodic `wal_checkpoint(TRUNCATE)` (§17.5). The values not given here are in Open.
5. Schema. `database/schema.sql` is applied at every start. Migrations are additive and protected (§17.5, §24.2).
6. Statements. Each connection caches prepared statements, keyed by the query constant. Queries live in `*-query.hxx` files, with UPPER_SNAKE names (§17.5, `RULES.md`).
7. Async API. Reads return `nacar::Task<nacar::Result<T>>`. A read runs on a reader connection through `database_.read(...)`, as in the §17.5 example (`EventRepository::findById`).
8. Errors. The module has an error catalog, `sqlite_errors`, with codes in the form `sqlite.<kebab-name>`. The examples are `sqlite.busy` and `sqlite.constraint` (§7.1, `RULES.md`, Errors).
9. Storage. `Instant` is stored as an integer count of milliseconds since the epoch. `CivilDate` is stored as TEXT `YYYY-MM-DD`. The primary key is `nacar::Uuid7` (§7.2, §7.5).
10. Live models. `database_.watch(QUERY, params)` returns a `LiveModel<Row>`, and the model applies range diffs (§17.5, Appendix A).

## Consequences

- Writes are serialised through one writer. Reads scale with the number of readers.
- A long read blocks a full checkpoint. A periodic `wal_checkpoint(TRUNCATE)` may not finish while readers are open (SQLite, WAL page).
- `watch` depends on a change source, and the proposal's source does not cover other connections. See Open.
- A watched table must be a rowid table, because the update hook does not fire for WITHOUT ROWID tables.
- The update hook callback may not change the connection. Any work the callback needs must be queued and run later.
- Vendoring makes the plugin responsible for SQLite security updates. The proposal does not say how that is done.

## Open

- Change source for `watch`. The proposal uses `sqlite3_update_hook` (§17.5). The hook belongs to one connection. If the writer is the only connection that changes data, the hook on the writer can see the writes, but readers' `LiveModel`s need to be told. If readers are to see writes made on other connections, a `PRAGMA data_version` check can detect that a commit happened, but it does not say which rows changed. Choose the mechanism and test it with one writer and several readers.
- What a range diff is for a row set: the hook gives a table name and a rowid, not the row. The proposal does not say how the model learns the new rows.
- Durability. `synchronous=NORMAL` can roll back the latest committed transactions after a power failure. The proposal chooses it and does not mention this. The owner decides whether to accept that or use `FULL`.
- Values: reader count, `busy_timeout`, the `mmap_size` bound and the checkpoint interval. The proposal gives none of them.
- Network filesystems. The proposal says WAL does not work on them. It does not say whether the plugin refuses such a path, or only documents it.
- Write API. §17.5 shows `database_.read` only. The write call, and the transaction API, are not described.
- Migration rules. §17.5 refers to rule 26 of Argus, which is not in this repository.
- Fuzz target. §17.3 lists `sqlite-fuzz.cc`. The proposal does not say what it fuzzes.
- Version pin. The vendored SQLite version and the update policy are not given.

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §7.1, §7.2, §7.5, §17.3, §17.4, §17.5, §19.1, §23, Appendix A, Appendix D (SQLite WAL, threads, SQLiteCpp, sqlite_orm).
- SQLite documentation, read on the dates of this ADR: https://www.sqlite.org/threadsafe.html, https://www.sqlite.org/wal.html, https://www.sqlite.org/c3ref/update_hook.html, https://www.sqlite.org/pragma.html#pragma_data_version.
- Licence identifier `blessing`: https://scancode-licensedb.aboutcode.org/blessing.html and https://spdx.org/licenses/.
- ADR [0029](0029-plugins-by-flag.md), platform files and anatomy of a plugin; ADR [0004](0004-platform-support.md).
- `RULES.md`, sections Errors and Naming.
