# Index scan benchmark

This standalone benchmark compares the complete execution time of an indexed range scan with a sequential scan using the equivalent inclusive range predicate.

Build and run it from the repository root:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_BENCHMARKS=ON
cmake --build build --target index_scan_benchmark -j
./build/index_scan_benchmark
```

The benchmark loads 20,000 rows, builds an index on `id`, and measures 1%, 10%, and 50% range selectivity. It performs two warm-up runs and reports the median of seven measured runs for each executor.

Both scans must return the same row count and checksum; otherwise the benchmark exits with an error. The reported speedup is sequential-scan time divided by index-scan time.

The benchmark includes executor initialization and consuming all matching tuples, but excludes table loading and index construction. Run it in Release mode and compare results on the same machine. It reports measurements rather than enforcing a fixed speedup threshold because timings vary by hardware and system load.

The GitHub Actions CI workflow also builds and runs this benchmark in Release mode. Its console output is uploaded as the `index-scan-benchmark-results` workflow artifact.
