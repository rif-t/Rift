# Stage 1 substage: operator dispatch

Parser-created expression and assignment nodes now carry an `Operator` code.
Semantic analysis and evaluation use that code for logical, comparison,
arithmetic, unary, and assignment dispatch. The existing public `operation`
strings and `decimalArithmetic(string, ...)` overload remain available; legacy
ASTs that set only the string take a fallback conversion path.

The code occupies existing padding: Release reports the same sizes as Stage 0
(`Expression` 216 bytes and `Statement` 320 bytes). Allocation counts and bytes
were unchanged for all 107 common workloads.

## Measurements

Seven interleaved processes per build; every timing is the median of seven
samples. Raw output is in `stage1_operator_paired_baseline_raw.txt` and
`stage1_operator_paired_after_raw.txt`. Process-median ranges are compared
directly.

| Workload | Baseline median | Operator codes | Change |
| --- | ---: | ---: | ---: |
| int32 arithmetic, 10,000 iterations | 6.912 ms | 6.025 ms | −12.8% |
| int64 arithmetic, 10,000 iterations | 6.923 ms | 5.737 ms | −17.1% |
| int128 arithmetic, 10,000 iterations | 7.102 ms | 5.977 ms | −15.8% |
| Local reads and writes, 10,000 iterations | 5.674 ms | 4.998 ms | −11.9% |
| Loop control and returns, 1,000 iterations | 737 μs | 620 μs | −15.9% |
| Nested expressions, 100 levels | 44.3 μs | 35.4 μs | −20.1% |

Across all 107 common workloads, 13 improved with non-overlapping process
ranges, none regressed beyond their ranges, and the rest overlapped. The
operator-code change is retained.

Release build and all 9 CTest tests passed. The API test verifies parser codes
for arithmetic, compound assignment, comparison, logical negation, and power,
and checks the retained decimal string overload.
