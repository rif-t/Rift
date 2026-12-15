# UInt128 division fast paths

For MSVC x64, division by a 64-bit divisor now uses `_udiv128` after splitting
the high quotient limb. Compilers that provide `unsigned __int128` use native
128-bit division for the full-width case. Other targets retain the existing
portable bit-loop fallback.

Seven independent Release processes before and after shared 120 workloads. The
division microbenchmark median fell from 172.79 ns/op (range 167.71–189.58) to
5.03 ns/op (5.02–5.09), a 97.1% reduction. UInt128 decimal formatting fell
from 413.70 ns/op (397.16–436.68) to 91.78 ns/op (88.32–189.97), a 77.8%
reduction. Across the full suite there were two non-overlapping wins, no
regressions, and 118 overlaps. Allocation counts did not change.

Release CTest passed all nine tests. `module_loader_api.cpp` now checks the
division identity and remainder bound across edge divisors and 1,024 random
128-bit dividends with both narrow and wide divisors. Raw runs are in
`stage4_divide_baseline_raw.txt` and `stage4_divide_after_raw.txt`.
