# Stage 1 substage: resolve loop members

Semantic analysis now tags validated loop member expressions (`iteration`,
`limit`, `break`, `continue`, and `restart`) with a `FastCall` code. The
evaluator uses that code and a view into the AST name instead of making target
and member substrings. Named loop targets still match against the active loop
stack. `Expression` remains 216 bytes.

I added regular and prepared nested-loop workloads and a regression test that
reads `outer.iteration` and `outer.limit` and exits with `outer.break` from an
inner loop.

## Measurements

Seven separate Release processes per revision with MSVC 19.52. Each workload
line is the median of seven samples; ranges are the min–max across process
medians. Raw output is in
`stage1_loop_members_baseline_raw.txt` and
`stage1_loop_members_after_raw.txt`.

| Workload | Before | Resolved loop members | Change | Allocations / bytes |
| --- | ---: | ---: | ---: | ---: |
| Nested loop member identifiers, regular | 103.640 μs (96.360–131.620) | 90.280 μs (88.700–158.040) | −12.9% | 227 / 14,304 → 227 / 14,304 |
| Nested loop member identifiers, prepared | 102.820 μs (87.100–137.920) | 80.900 μs (80.160–132.800) | −21.3% | 111 / 3,552 → 111 / 3,552 |

Both targeted timing ranges overlap, so they do not establish a reliable win
for those specific workloads. Across all 120 common workloads, however, 16
improved beyond their process-median ranges, none regressed beyond its range,
and the rest overlapped. The change is retained. Release build and all 9 CTest
tests passed.
