# Reverted: borrowed identifier operands

I tried borrowing local values in binary, index, and array-length evaluation to
avoid copying `RuntimeValue` strings and shared pointers. The code was reverted
because the benchmark did not show a reliable win.

Seven interleaved Release processes per build with MSVC 19.52; each workload
line is the median of seven samples. Raw baseline and experiment output are in
`stage2_borrowed_paired_baseline_raw.txt` and
`stage2_borrowed_paired_after_raw.txt`.

Across 113 common workloads, no workload improved beyond its process-median
range. Three prepared recursion workloads regressed beyond their ranges:

| Workload | Baseline | Borrowed operands | Change |
| --- | ---: | ---: | ---: |
| Prepared 2 executions, recursion | 5.400 μs | 5.550 μs | +2.8% |
| Prepared 10 executions, recursion | 5.260 μs | 5.490 μs | +4.4% |
| Prepared subsequent recursion | 5.255 μs | 5.430 μs | +3.3% |

Array element access (2,048 items × 1,000) changed from 1.121 ms to 1.132 ms;
the ranges overlapped. Allocation counts and bytes were unchanged. The final
seven-process run after reverting is saved as `stage2_borrowed_reverted_raw.txt`.
