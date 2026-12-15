# Baseline profile

Captured 2026-12-15 on the Windows host with MSVC 19.52.37029, Release.
`benchmarks/stage0_paired_after_raw.txt` contains seven separate benchmark
processes and their raw output. Each benchmark line is itself the median of
seven samples.

## Sampling profile status

Windows Performance Recorder's CPU profile could not start: it returned
`0xc5585011` while trying to enable the system performance profiling policy.
Visual C++ Build Insights `vcperf /start /noadmin` also could not start because
the host has not enabled its required user-control policy. No elevated trace was
collected, so this report does not claim symbol-level sample counts.

## Workload hotspots

These are the slowest measured end-to-end workloads, not sampled function
hotspots. They provide a reproducible baseline until a sampling trace can be
collected on a host where profiling is enabled.

| Workload | Median time | Allocations / run | Bytes / run |
| --- | ---: | ---: | ---: |
| int32 array fill, sum, and sort (128 items) | 7.196 ms | 8,845 | 310,103 |
| int32 arithmetic (10,000 iterations) | 6.965 ms | 10,068 | 325,328 |
| int64 arithmetic (10,000 iterations) | 7.038 ms | 10,068 | 325,328 |
| int128 arithmetic (10,000 iterations) | 7.055 ms | 10,068 | 325,328 |
| Local reads and writes (10,000 iterations) | 5.665 ms | 10,066 | 325,184 |
| Nested integer loops (80 × 80) | 4.523 ms | 6,669 | 220,064 |
| Parse 3,000 declarations | 4.537 ms | 12,048 | 8,473,460 |

The benchmark reported `sizeof(RuntimeValue) = 40`, `sizeof(Expression) = 216`,
and `sizeof(Statement) = 320` bytes. Allocation counts include ordinary
`new`/`new[]` calls only and do not include allocator metadata or aligned
allocations.
