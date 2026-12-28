# lsm-kv

A C++20 key-value engine for Linux with a four-level LSM tree, write-ahead logging, concurrent readers and a TCP interface built on `epoll`. The engine follows LevelDB's storage design and uses the C++ standard library and Linux system calls at runtime.

**How much work does a failed lookup do?** In a [500,000-key benchmark](docs/BENCHMARKS.md), enabling Bloom filters reduced average SSTable data-block reads per missing key from **1.539 to 0.013**. The benchmark used a single client thread, a warm OS page cache and a 4 MiB MemTable on WSL2. The counters measure logical block reads inside the engine.

[Storage API](include/kv/db.h) · [Design decisions (中文)](docs/DECISIONS.md) · [Benchmark methodology](docs/BENCHMARKS.md)

## Build and test

Use Linux or WSL2, a C++20 compiler such as GCC 11+, CMake 3.20+ and Bash. The test build fetches GoogleTest 1.14.0. See [offline builds and sanitizer setup](docs/TROUBLESHOOTING.md) for alternatives.

```bash
CMAKE_BUILD_PARALLEL_LEVEL=2 scripts/build_and_test.sh
```

The script builds `libkv.a`, `kv_server`, `kv_cli`, `db_bench` and the tests under `build/`, then runs CTest. To run just the recovery and differential checks again, use

```bash
ctest --test-dir build -R 'WalTest|MatchesStdMap' --output-on-failure
```

## Try a range scan

Start the server in one terminal with a dedicated database directory. Use loopback on a trusted machine. Omitting `--bind` listens on all IPv4 interfaces, and the protocol has no authentication or TLS.

```bash
./build/kv_server --bind 127.0.0.1 --port 6380 --dir ./kvdata
```

In a second terminal, insert two keys, delete one, then scan the half-open interval `[p:1, p:3)`.

```bash
printf 'SET p:1 red\nSET p:2 blue\nDEL p:1\nSCAN p:1 p:3\n' | ./build/kv_cli --port 6380
```

With a fresh directory, the three updates return `OK` and the scan returns `p:2 blue` followed by `END`. Stop the server with Ctrl+C, restart it with the same directory and run `./build/kv_cli --port 6380 GET p:2` to check recovery. The [line protocol](include/kv/protocol.h) limits scans to 1,000 rows.

## Storage and concurrency

| Operation | Implementation | Trade-off |
| --- | --- | --- |
| [Write](src/db.cpp) | A mutex serializes writers. Each appends a CRC32-protected WAL record before updating a skip list. | Once the active table fills, an outstanding flush or a backlog of L0 files can stall writers. |
| [Read](src/version.cpp) | Readers retain shared ownership of the active and frozen tables and an immutable file version. The lookup checks overlapping L0 tables newest first, then binary-searches at most one file per deeper level. | A tombstone stops the search. Each candidate [SSTable](src/sstable.cpp) keeps its index and optional Bloom filter in memory. |
| [Scan](src/merging_iterator.cpp) | Copy in-memory tables and merge ordered streams, resolving duplicate keys by recency. | Copying all in-memory records can dominate short scans. Selecting the next key takes O(k) comparisons across k streams. |
| [Compact](src/compaction.cpp) | One [background worker](src/db_background.cpp) prioritizes flushes and merges overlapping ranges. A merge can drop a tombstone when no deeper file range covers its key. | This simplifies version publication. A long compaction can delay the next flush. |

On restart the engine loads the MANIFEST and replays the valid prefix of each live [WAL](src/wal.cpp). A flush synchronizes the new table and replaces the MANIFEST before retiring the old log. By default, writes can remain in the OS page cache. [`sync_wal`](include/kv/options.h) requests `fdatasync` per record. The recovery tests cover truncated logs and restarts, with no exhaustive power-loss guarantee.

## Correctness checks

- [WAL recovery](tests/wal_test.cpp) truncates a four-record log at every byte offset and checks the recovered records and byte count.
- A [process recovery test](tests/server_restart.sh) waits for acknowledged updates on loopback, kills the server, reopens the same directory and verifies the surviving value and deletion. The OS and page cache remain live.
- [Differential tests](tests/db_fuzz_test.cpp) run 20,000 randomized steps per configuration across four fixed seeds against `std::map`, including range scans, compaction and restarts.
- [Concurrency tests](tests/concurrency_test.cpp) exercise readers during writes and multiple competing writers. [TCP tests](tests/server_test.cpp) cover fragmented lines, pipelining and eight concurrent clients.

This experimental engine exposes the latest value per key. It has no MVCC snapshots or application-level block cache. The [single reactor](src/server.cpp) executes commands synchronously, so a slow scan or write stall delays unrelated connections.
