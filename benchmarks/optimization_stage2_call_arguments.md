# Stage 2 substage: reuse call argument buffers

User calls, `std.types` builtins, and `println` now use a per-interpreter pool
of argument vectors indexed by active evaluation depth. The vectors retain
capacity between calls. Nested argument expressions receive another buffer,
so evaluating a call inside an outer call or print does not overwrite the
outer arguments. A focused interpreter case checks nested calls, eight
parameters, `type_of`, and nested `println` arguments.

## Measurements

Seven independent Release processes per revision with MSVC 19.52. Each
workload line is the median of seven samples; this report gives the median and
min–max range of the seven process medians. Raw output is in
`stage2_call_args_baseline_raw.txt` and `stage2_call_args_after_raw.txt`.

| Workload | Before | After | Change | Allocations / bytes before → after |
| --- | ---: | ---: | ---: | ---: |
| Regular 100 executions, function calls and recursion | 10.683 μs (9.263–14.108) | 9.068 μs (8.960–9.193) | −15.1% | 78 / 6,512 → 69 / 6,152 |
| Prepared subsequent execution, function calls and recursion | 5.313 μs (5.239–9.016) | 5.008 μs (4.946–5.137) | −5.7% | 9 / 360 → 0 / 0 |
| 500 calls with 8 parameters | 1.319 ms (1.155–1.820) | 1.222 ms (1.150–1.902) | −7.3% | 1,128 / 186,720 → 628 / 26,720 |
| 1,000 shallow function calls | 930.440 μs (898.780–1,128.700) | 894.300 μs (874.060–1,520.940) | −3.9% | 2,087 / 79,560 → 1,087 / 39,560 |

Across 113 common workloads, two improved beyond their process-median ranges,
none regressed beyond its range, and the rest overlapped. In particular, the
8-parameter and shallow-call timings overlap, so those are allocation
reductions rather than claimed reliable timing wins. The call-buffer reuse is
retained. The Release build succeeded and all 9 CTest tests passed.
