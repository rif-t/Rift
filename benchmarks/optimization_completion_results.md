# Runtime optimization completion results

## Scope and method

This pass closes the remaining runtime investigation without changing runtime
semantics or adding a speculative optimization. The existing timing and
allocation evidence did not identify a safe semantic-analysis or array-argument
change with a reliable end-to-end win. The changes here add prepared-program
coverage and benchmark separation.

The Release benchmark was run in seven separate processes. Each process warms
each workload and reports the median of seven `steady_clock` samples; values
below are medians across the seven process medians, with min–max variability.
Nanosecond-scale execution is batched, and preparation validation is measured
100 times per sample. Counts cover ordinary `new`/`new[]` calls and requested
bytes only: aligned allocations, allocator metadata, and peak memory are not
included. The full output is preserved in
[`optimization_completion_raw.txt`](optimization_completion_raw.txt).

The existing profiling investigation could capture WPR traces but did not have
WPA or VS Profiler available to inspect sampled call stacks. This pass therefore
uses controlled Release timings and allocation counts, not exclusive CPU-time
attribution.

## Semantic analysis

The analyzer continues to scale close to linearly for this local-variable
workload. These current results show the median and process range:

| Locals | Time | Allocations | Allocated bytes |
| ---: | ---: | ---: | ---: |
| 10 | 5.12 μs [4.78–6.86] | 90 | 8,928 |
| 50 | 18.63 μs [18.03–34.57] | 295 | 30,663 |
| 100 | 35.91 μs [35.33–52.84] | 549 | 64,429 |
| 200 | 80.92 μs [67.36–114.46] | 1,050 | 97,004 |
| 500 | 182.36 μs [173.33–206.69] | 2,554 | 215,970 |
| 1,000 | 369.21 μs [361.63–410.15] | 5,058 | 442,382 |

The current 200-local median is 80.92 μs versus 66.74 μs in the prior package
and 47.95 μs in the original baseline. At 500 locals, this pass measured
182.36 μs versus 173.13 μs in the prior package and 127.02 μs in the original
baseline. The process ranges overlap for the current and prior measurements.
There is no new call-stack evidence to identify which metadata map or
allocation path should change, so no analyzer implementation change is
claimed.

The earlier unified metadata side-table experiment regressed analysis and
local-heavy workloads. That result is documented in
[`optimization_analysis_metadata.md`](optimization_analysis_metadata.md); this
pass did not repeat it. Indexed resolution, lexical scopes, shadowing, type
checks, and diagnostics remain unchanged.

## Prepared execution

Four non-empty programs cover arithmetic and local access, recursive calls,
loops, and array mutation with copy-on-write. The benchmark measures
`validateProgram()` separately as the preparation-validation cost, then
separates a fresh interpreter's first execution from a reused interpreter's
subsequent executions. It also benchmarks ordinary and prepared APIs at 1, 2,
5, 10, 100, and 1,000 executions. Parsing is separate from validation and
execution.

| Program | Preparation validation | First prepared run | Subsequent prepared run | Ordinary `run()` | Ordinary allocations / bytes per run |
| --- | ---: | ---: | ---: | ---: | ---: |
| Arithmetic and variables | 2.29 μs [2.28–3.97] | 1.03 μs [0.96–1.70] | 0.82 μs [0.79–1.27] | 3.24 μs [3.21–3.73] | 45 / 3,304 |
| Recursion | 3.98 μs [3.91–4.01] | 8.03 μs [7.97–8.17] | 6.85 μs [6.77–6.90] | 11.35 μs [11.09–13.69] | 78 / 6,512 |
| Loops | 3.31 μs [3.08–3.40] | 5.36 μs [5.33–5.48] | 5.13 μs [5.01–8.55] | 8.42 μs [8.35–10.43] | 74 / 5,440 |
| Arrays and COW | 3.32 μs [3.28–3.72] | 1.60 μs [1.50–1.61] | 1.28 μs [1.26–1.35] | 4.74 μs [4.69–5.63] | 69 / 5,976 |

The regular and prepared timings above use batches of 1,000 executions. The
benchmark also records batches of 1, 2, 5, 10, and 100. Matching prepared runs
allocated 0/0, 9/360, 9/288, and 7/544
allocations/bytes per run, respectively. The change with call depth and arrays
comes from execution itself; prepared execution skips repeated analysis, not
runtime allocations.

Using `preparation / (ordinary-run − subsequent-prepared-run)`, the estimated
break-even is about one execution for each of the four samples. The loop
estimate is close to one, so treat that result as approximate given the timing
spread. This includes validation cost but excludes parsing and assumes the
caller can move an already-parsed `Program` into `prepareProgram()`.

Standalone `Interpreter` construction plus destruction measured 13.46 ns
[11.48–14.67], with no ordinary allocations. Runtime setup happens inside
`runValidated()` rather than a separately callable initialization stage, so
that setup is included in the first-execution measurement above; isolating it
further would require a runtime code change.

The existing empty-main comparison was repeated: ordinary `run()` measured
1.331 μs [1.164–1.468], 28 allocations and 2,368 bytes; prepared execution
measured 28 ns [27–41], zero allocations and zero bytes. That large ratio is
specific to an empty main and should not be generalized to executing programs;
the non-empty rows above show the smaller gains when execution has real work.

The API test now moves a `PreparedProgram`, exercises recursion, a loop,
function argument mutation and COW, and runs the same prepared program twice
through one interpreter. Both runs must print the original caller array and the
expected arithmetic result, checking that runtime state resets and the AST and
analysis metadata remain usable. Existing language tests also cover nested
arrays, aliases, returns, large arrays, read-only arguments, and value
semantics.

## Ordinary runtime and array arguments

The ordinary empty-main result remains above the original 1.105 μs baseline;
this pass measured 1.331 μs. The prior matched investigation reduced the
pre-fix result from 1.436 to 1.360 μs by avoiding a redundant function-name
table, while retaining validation on every compatibility `run()` call. The
current result is within that earlier measured range and does not support
another validation-removal or dispatch change.

The existing 2,048-element, 100-call array-argument workload measured
587.7 μs [545.3–639.5], with 2,363 allocations and 573,772 bytes. Mutating an
argument measured 1.331 ms [1.291–1.408], with 2,559 allocations and 8,776,660
bytes. Both show wide timing spread; no reliable reduction was established.
The prior move-based argument trial was reverted because repeated measurements
did not establish a win or fewer allocations. Shared-pointer COW remains
unchanged. Existing tests confirm modifying an argument cannot change the
caller array.

## Before / current / final comparison

The final runtime is identical to the current runtime before this task; no
performance code was changed. The final benchmark changes improve measurement
coverage only. Historical A/B numbers come from the existing matched reports;
the latest figures above are the final rerun and naturally vary by process.

| Workload | Original baseline | Current before this task | Final rerun |
| --- | ---: | ---: | ---: |
| Semantic analysis, 200 locals | 47.95 μs | 66.74 μs | 80.92 μs [67.36–114.46] |
| Semantic analysis, 500 locals | 127.02 μs | 173.13 μs | 182.36 μs [173.33–206.69] |
| Ordinary no-op `run()` | 1.105 μs | 1.343 μs | 1.331 μs [1.164–1.468] |
| Prepared no-op run | — | 26 ns [24–32] | 28 ns [27–41] |
| Array args, 2,048 items × 100 calls | 622.33 μs | 578.27 μs | 587.67 μs [545.33–639.50] |

Sources: [`regression_optimization_results.md`](regression_optimization_results.md)
and [`optimization_package_2.md`](optimization_package_2.md). The final/current
timing differences are measurement variation; there was no intervening runtime
change.

## Reassessed and rejected changes

- **Semantic metadata lookup:** no new profile points to a particular lookup
  cost, and a previous unified side table regressed measured workloads. No new
  representation was added.
- **Move-based array arguments:** the prior trial was reverted and did not show
  a repeatable benefit. It remains rejected.
- **Custom reference counting:** the available end-to-end data does not isolate
  `shared_ptr` as a dominant cost. Replacing it would add ownership risk without
  a demonstrated improvement, so the standard COW implementation stays.
- **Ordinary runtime validation:** it is part of the existing API contract.
  Reusable validation is opt-in through `PreparedProgram`; the compatibility
  API keeps validating each run.

## Verification and remaining limits

- Release build succeeded for `rift`, `rift_module_loader_api_test`, and
  `rift_bench`.
- CTest passed all 9 targets.
- Seven independent benchmark process outputs are preserved in
  [`optimization_completion_raw.txt`](optimization_completion_raw.txt).
- `git diff --check` and final diff/history review are recorded with the task
  changes.

Remaining bottlenecks are repeated semantic metadata construction for callers
using ordinary `run()`, parser allocation volume, and runtime allocations for
function calls and array mutation. This pass did not establish evidence for a
safe implementation change to those paths. Peak memory and sampled CPU call
stacks remain unmeasured.
