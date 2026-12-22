# Stage 1 substage: cache local slots on expressions

Semantic analysis now stores each identifier's resolved local slot directly on
the expression. The evaluator uses it for local reads, `append` receivers,
and type inspection, avoiding the `AnalysisResult::expressions` hash lookup.
The existing side table remains available through the public analysis API.

## Measurements

Seven separate Release processes per revision with MSVC 19.52. Each workload
line is the median of seven samples; ranges are the min–max across process
medians. Raw output is in
`stage1_local_slot_baseline_raw.txt` and
`stage1_local_slot_after_raw.txt`.

| Workload | Before | Direct local slots | Change |
| --- | ---: | ---: | ---: |
| Loop control and returns, 1,000 iterations | 619.280 μs (603.900–736.160) | 590.420 μs (588.220–595.860) | −4.7% |
| Loop control calls, 100 loops | 72.820 μs (71.940–114.680) | 70.500 μs (70.260–71.700) | −3.2% |
| Prepared 5 loop executions | 4.540 μs (4.460–7.680) | 4.400 μs (4.340–4.440) | −3.1% |

Across 120 common workloads, three improved beyond their process-median
ranges, none regressed beyond its range, and the rest overlapped. The 10,000
iteration local-read workload's median fell by 12.5%, but its process ranges
overlap, so I do not count that as a reliable win.

The extra slot adds 8 bytes to each `Expression`: `sizeof(Expression)` rises
from 224 to 232 bytes. For the 3,000-expression parse sample, the object-size
estimate and total ordinary allocation bytes each rise by 24,000 bytes;
allocation count stays at 12,048. The Release build and all 9 CTest tests pass.
