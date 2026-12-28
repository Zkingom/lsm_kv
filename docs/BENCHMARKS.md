# Read amplification and write cost

The [original WSL2 results](archive/PROGRESS.md) from commit `2549cc7` record one run per configuration on an Intel Core i7-12700H, Ubuntu 24.04 under WSL2, ext4, Release `-O2`. The database held 500,000 synthetic 16-byte keys with 100-byte values. The benchmark used a single foreground thread, the engine's background worker, the default asynchronous WAL policy and warm OS page-cache conditions. No confidence intervals or repeated trials are available.

## Bloom filter comparison

After `fillrandom`, [db_bench](../bench/db_bench.cpp) draws existing keys with a fixed seed. For misses, it appends `x` to each sampled key to keep misses interleaved with the stored keys. The MemTable threshold was 4 MiB.

| Lookup | Bloom filter | Operations/s | Data-block reads per lookup |
| --- | --- | ---: | ---: |
| Missing | Off | 43,213 | 1.539 |
| Missing | On, 10 bits/key | 941,405 | 0.013 |
| Present | Off | 46,661 | 1.388 |
| Present | On, 10 bits/key | 60,921 | 0.993 |

A filter rejection avoids the whole [block read and decode](../src/sstable.cpp). The counter records calls to `Table::ReadDataBlock`. A call can hit the page cache, and multiple tables may cover one key. This ratio is neither a hardware I/O count nor a filter false-positive rate.

## MemTable size and scan cost

| Threshold | Random inserts/s | SSTable write amplification | Scan calls/s |
| --- | ---: | ---: | ---: |
| 1 MiB | 74,753 | 8.61× | 3,189 |
| 4 MiB | 226,253 | 4.60× | 760 |
| 16 MiB | 274,014 | 1.74× | 91 |

Larger in-memory tables coincided with lower write amplification and slower short scans. [MemTable::NewIterator](../src/memtable.cpp) copies the table even for a small requested range. Each scan starts at a random key and requests up to 100 rows. The matrix contains 5,000 scans per tested threshold.

The write ratio divides bytes of SSTables emitted by flushes and compactions by the key and value bytes submitted by the client. It excludes WAL and metadata writes. The write timer includes stalls but stops before waiting for background work to drain. Statistics are collected after that wait. An active MemTable may still contain unflushed data.

## Reproduce the workloads

After [building the project](../README.md), run the full [matrix](../scripts/run_bench.sh) or the two focused commands below. The focused runs omit the sequential fill and scan and may differ from the historical matrix.

```bash
CMAKE_BUILD_PARALLEL_LEVEL=2 scripts/run_bench.sh build 500000
```

```bash
for bloom in 0 1; do
  ./build/db_bench --num=500000 --memtable_kb=4096 --bloom="$bloom" \
    --benchmarks=fillrandom,readrandom,readmissing
done
```

The harness reports in-process timing, including key construction, and excludes TCP. It creates temporary databases by default. With `--dir=PATH`, this version retains each fill in a numbered subdirectory under a new `PATH/kvbench-*` run directory. Use a dedicated benchmark volume and record its filesystem, cache state, compiler, CPU and run count when comparing results.
