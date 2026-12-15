# Stage 2 substage: string concatenation

Binary string addition now moves its owned left operand into the result and
reserves space before appending. Compound `string +=` evaluates the right side
before moving the current value, then reuses that buffer. This also preserves
self append (`text += text`).

Seven interleaved Release processes per build with MSVC 19.52; each workload
line is the median of seven samples. Raw output is in
`stage2_string_paired_baseline_raw.txt` and
`stage2_string_paired_after_raw.txt`.

| Workload | Baseline median | Optimized median | Change | Allocations | Bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| String building, 300 appends | 233.067 μs | 123.833 μs | −46.9% | 1,112 → 378 | 1,011,030 → 22,528 |
| String concatenation, 150 steps | 125.098 μs | 119.250 μs | −4.7% | 668 → 526 | 92,624 → 70,096 |

Across 113 common workloads, 4 improved with non-overlapping process ranges,
none regressed beyond their ranges, and the rest overlapped. Release build and
all 9 CTest tests passed, including binary concatenation, char/string pairs,
compound concatenation, and self append.
