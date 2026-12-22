# Stage 1 substage: resolve builtin calls

Semantic analysis now assigns a compact `FastCall` code to `append`, loop
`.skip` and `.break_if`, and `std.types` functions. Evaluation dispatches from
that code instead of checking namespace prefixes and function names on every
call. Type builtin execution uses a switch over the resolved code. The code
uses existing `Expression` padding: `sizeof(Expression)` stays 216 bytes, and
the benchmark allocation counts and bytes did not change.

The benchmark suite now includes prepared and regular `std.types` calls,
repeated loop-control calls, and an `append` workload. A regression test
confirms a user function named `to_int32` still resolves as a user function
when `std.types` is not imported.

## Measurements

Seven separate Release processes per revision with MSVC 19.52. Each workload
line is itself the median of seven samples; the ranges below are the min–max
across process medians. Raw output is in
`stage1_builtin_baseline_raw.txt` and `stage1_builtin_after_raw.txt`.

| Workload | Before | Resolved calls | Change | Allocations / bytes |
| --- | ---: | ---: | ---: | ---: |
| Prepared `std.types` calls, 100 loops | 215.220 μs (213.020–245.880) | 140.200 μs (138.760–142.780) | −34.9% | 301 / 9,632 → 301 / 9,632 |
| `std.types` calls, 100 loops | 223.760 μs (221.380–227.900) | 147.640 μs (146.740–178.240) | −34.0% | 398 / 18,216 → 398 / 18,216 |
| Loop-control calls, 100 loops | 78.740 μs (77.600–79.480) | 72.440 μs (72.120–73.680) | −8.0% | 275 / 13,104 → 275 / 13,104 |
| `append`, 300 items | 310.460 μs (308.700–320.620) | 297.820 μs (296.720–309.680) | −4.1% | 712 / 65,517 → 712 / 65,517 |

Across 118 common workloads, 24 improved beyond their process-median ranges,
none regressed beyond its range, and the rest overlapped. The `append` timing
ranges overlap, so its measured change is not counted as a reliable timing
win. Release build and all 9 CTest tests passed.
