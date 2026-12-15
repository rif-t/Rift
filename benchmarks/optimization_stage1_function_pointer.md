# Stage 1 substage: cache selected function pointers

Semantic analysis now stores each resolved user `Function*` on its call node.
The evaluator reads that pointer directly instead of looking it up in
`AnalysisResult::expressions` on every call. The existing public analysis map
is retained.

## Measurements

Seven separate Release processes per revision with MSVC 19.52. Each workload
line is the median of seven samples; ranges are the min–max across process
medians. Raw output is in
`stage1_function_ptr_baseline_raw.txt` and
`stage1_function_ptr_after_raw.txt`.

| Workload | Before | Direct pointer | Change |
| --- | ---: | ---: | ---: |
| Prepared subsequent recursion | 4.876 μs (4.817–7.752) | 4.607 μs (4.578–4.681) | −5.5% |
| Prepared 2 recursive executions | 5.050 μs (5.000–7.500) | 4.800 μs (4.700–4.850) | −5.0% |
| Prepared 5 recursive executions | 5.040 μs (4.940–8.160) | 4.720 μs (4.680–4.780) | −6.3% |

Across 120 common workloads, 22 improved beyond their process-median ranges,
none regressed beyond its range, and the rest overlapped. Runtime allocation
counts for these prepared calls were unchanged.

The pointer increases `sizeof(Expression)` from 216 to 224 bytes. The
3,000-expression AST object-size estimate rises by 24,000 bytes, and total
ordinary allocation bytes for that parse sample rise by the same 24,000 bytes
(8.473 MB to 8.497 MB); allocation count remains 12,048. The extra AST memory
is retained for the repeatable prepared-call wins and is recorded for the
later AST-layout stage. Release build and all 9 CTest tests passed.
