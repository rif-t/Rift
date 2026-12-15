# Scalar integer arithmetic fast paths

Added 64-bit low-limb paths for integer addition, subtraction, multiplication,
and comparison. MSVC x64 uses carry/borrow and multiply intrinsics; GCC and Clang
use overflow builtins with a native 128-bit product fallback. Wider operands
continue through `UInt128`. Successful width checks now use direct limb limits,
avoiding construction of a type string on each arithmetic operation.

The Release build succeeded and all 9 CTest targets passed, including new
boundary cases across `int8` through `int128`, unsigned widths, 64-bit overflow,
underflow, comparison, and a 64-bit by 64-bit product retained in `int128`.

Seven independent processes measured 120 workloads before and after: 51 reliable
wins, no non-overlapping regressions, and 69 overlapping workloads. Selected
medians and process ranges:

| Workload | Before | After |
| --- | ---: | ---: |
| `int32 arithmetic (10000 iterations)` | 4.58 ms (4.36–4.94) | 3.54 ms (3.50–4.38) |
| `int64 arithmetic (10000 iterations)` | 4.60 ms (4.47–5.24) | 3.54 ms (3.52–4.27) |
| `int128 arithmetic (10000 iterations)` | 4.77 ms (4.47–5.85) | 3.58 ms (3.51–3.76) |
| `end-to-end nested integer loops (80 x 80)` | 3.15 ms (2.94–3.24) | 2.30 ms (2.29–2.33) |
| `local reads and writes (10000 iterations)` | 4.00 ms (3.66–4.37) | 3.06 ms (3.04–3.15) |
| `end-to-end int32 array fill, sum, and sort` | 5.59 ms (5.20–6.11) | 5.01 ms (4.92–5.13) |

Allocation counts and bytes were unchanged for all workloads. Runtime and AST
type sizes were unchanged. Raw measurements are in
[`stage4_integer_fastpath_baseline_raw.txt`](stage4_integer_fastpath_baseline_raw.txt)
and [`stage4_integer_fastpath_after_raw.txt`](stage4_integer_fastpath_after_raw.txt).
