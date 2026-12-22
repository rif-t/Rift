# Stage 2 substage: integer conversions

Integer-to-float, double, and decimal conversions no longer format the
`WideInteger` as a string on the common one-limb path. Floating conversions
round the magnitude directly at the destination precision. Multi-limb decimal
inputs still use `Decimal::parse` to preserve its current overflow behavior.

The API test compares the old string-based conversions with the new path for
270 signed and unsigned values, including floating-point halfway cases, 64 and
128 bit limits, and deterministic random magnitudes. It also checks mixed
integer/float, integer/double, and integer/decimal arithmetic.

## Measurements

Seven interleaved Release processes per build with MSVC 19.52; each workload
line is the median of seven samples. Raw output is in
`stage2_conversion_paired_baseline_raw.txt` and
`stage2_conversion_paired_after_raw.txt`.

| Workload | Baseline median | Direct conversions | Change | Allocations | Bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| Integer to float/double/decimal, 100 iterations | 127.660 μs | 64.560 μs | −49.4% | 480 → 183 | 24,600 → 10,344 |

Across 113 common workloads, 10 improved with non-overlapping process ranges,
none regressed beyond their ranges, and the rest overlapped. The conversion
change is retained. Release build and all 9 CTest tests passed.
