# Controlled semantic-analysis benchmark results

## Conclusion

The `68.1 μs` versus `80.92 μs` historical difference is not evidence of a code regression. Those seven-process result ranges overlap substantially (`67.129–68.871 μs` and `67.360–114.456 μs`), and a two-sided exact Mann–Whitney test on the process medians gives `p = 0.165`. The difference is not statistically established by those samples. An 18.8% change would matter if repeatable, but this run-to-run variation is too large to claim that it is real. The historical reports did not record CPU load, so background load cannot be blamed.

In the controlled common-harness run, the current implementation measured `71.645 μs` at 200 locals, versus `70.727 μs` for the prior analysis optimization (`+1.30%`). The analyzer's validation path is materially unchanged between those commits; the later change adds the `PreparedProgram` constructor, which is outside this benchmark path. That 1.30% difference is within observed run-to-run variability and is not practically meaningful here.

The original baseline is faster: `48.487 μs` at 200 locals versus `71.645 μs` currently (`47.76% slower`, baseline/current time ratio `0.677×`). That broader difference tracks real code changes. Commit `7f872fdb` added local-slot metadata during semantic analysis for indexed local access; commit `74003dc` then reduced some large-scope map overhead with `string_view` keys and reservation. The latter improves the indexed-local version, but does not remove the added slot bookkeeping. This does not explain the 68.1-versus-80.92 difference, which compares later versions.

## Revisions and source inspection

| Label | Commit | Role |
| --- | --- | --- |
| A | `1b89375a41b073ebda7f0b36bdc6d50a81a1c8d6` | Original semantic-analysis benchmark baseline |
| B | `74003dc07ade5e398689c286a8d9320b563432c6` | Previous large-scope semantic-analysis optimization |
| C | `5ada44101434cde0c5edafff79f92292eacf7583` | Current implementation at measurement time (`HEAD`) |

The local-slot analysis work entered in `7f872fdb0715fd739ac0940f3380777bab0e1a7e`. The later analyzer change in `74003dc` uses AST-backed `string_view` scope keys and reserves declarations. Between B and C, `validateProgram()` itself did not change; C adds `PreparedProgram` construction around validation. This wrapper is not called by the benchmark.

The historical benchmark harness is not byte-for-byte identical across all revisions. It grew to include more workloads, and the analyzer-specific optimization added an explicit warm-up call. The semantic workload stayed at local declarations plus assignments and validates a previously parsed `Program`; it uses 100 validations per timed sample and seven steady-clock samples. The historical timing window also counts ordinary allocations. This controlled run instead used one temporary, identical harness for all three commits, with a longer warm-up and no allocation-hook instrumentation. Thus A/B/C are directly comparable to each other, while absolute comparisons with historical reports have a methodology limitation.

## Machine and build

- Windows 10 Pro 26H2, build 26300 (registry information).
- Intel Core i5-12400, 6 cores / 12 logical processors. CPU model and counts came from the Windows registry and .NET; CIM access was unavailable.
- Registry `~MHz` reported 2496 MHz, which is a nominal-frequency indicator. Dynamic/instantaneous frequency was unavailable.
- CPU temperature was unavailable: Windows CIM and ACPI thermal-zone queries were blocked or returned no reading.
- CMake 4.4.4; Visual Studio 18 2026 generator; MSVC 19.51.36260.0; x64; C++23 (`stdcpplatest`). Release flags: `/O2 /Ob2 /DNDEBUG` (CMake Release defaults).
- Each commit was built separately from its own Git archive with the same compiler, generator, configuration, flags, and common benchmark source. Builds completed before measurement; no benchmark or compiler process was running during the idle observation.

## System load observations

For 60 seconds before measurement, process CPU-time deltas estimated total CPU utilization at `0.0–0.2%` (12 samples, five seconds apart; average about `0.1%`). The Windows performance-counter API was unavailable, so this is an estimate, not a hardware counter. During the matrix, estimated CPU time from other live processes was generally below 2%; the estimate peaked at about 1.9%. The benchmark process itself is excluded from that estimate. No unusually high background load was observed, but the available method can miss brief processes that start and exit between samples. No power setting or system configuration was changed.

## Workload and method

A single generated `func main()` declares `N` integer locals (`value0` through `valueN-1`) and then assigns `+= 1` to each. The exact same source-generation and measurement program was compiled against A, B, and C. Tokenization and parsing occur once before timing. The timed operation is only `validateProgram(parsedProgram)`; it does not parse or execute the program.

Each process warms the analyzer for at least one second in batches of 100 validations, then records seven samples, each containing 100 validations. The reported observation is the median of those seven ns/validation samples. There are 15 independent benchmark processes per revision and workload, launched serially. Revision order rotates through A-B-C, B-C-A, and C-A-B. One 100-local C run had a clear sample outlier pattern and a process median over 10% above the C workload median; it is retained and flagged in the raw file, excluded from the summary, and replaced with an extra C run. All other recorded runs remain in the summary. Raw pilot runs with a clear within-process downward trend are preserved but excluded.

Variability below reports the median of process medians, their min–max range, and the coefficient of variation (CV) across the 15 process medians. `ns` values are rounded to the nearest nanosecond.

## Results

Each cell gives median `[min–max]`, then process-to-process CV.

| Locals | A: original baseline | B: prior optimization | C: current |
| ---: | ---: | ---: | ---: |
| 100 | 25,285 [24,880–26,293] ns; 1.33% | 37,159 [36,771–40,376] ns; 2.43% | 37,327 [36,908–38,249] ns; 1.12% |
| 200 | 48,487 [48,077–49,193] ns; 0.60% | 70,727 [69,721–73,586] ns; 1.36% | 71,645 [69,442–76,768] ns; 2.53% |
| 500 | 128,510 [124,819–134,855] ns; 2.58% | 181,791 [178,865–194,629] ns; 2.33% | 181,047 [178,448–188,661] ns; 1.42% |
| 1,000 | 256,747 [253,327–282,167] ns; 3.67% | 369,298 [366,532–391,871] ns; 2.37% | 369,958 [366,036–380,567] ns; 1.24% |

Percentage change is computed from the median timings. “Baseline/current” is the A time divided by the other revision's time; values below 1.0× mean slower than A.

| Locals | B vs A | C vs A | Baseline/current ratio (B / C) | C vs B |
| ---: | ---: | ---: | ---: | ---: |
| 100 | +46.96% | +47.63% | 0.680× / 0.677× | +0.45% |
| 200 | +45.87% | +47.76% | 0.686× / 0.677× | +1.30% |
| 500 | +41.46% | +40.88% | 0.707× / 0.710× | −0.41% |
| 1,000 | +43.84% | +44.09% | 0.695× / 0.694× | +0.18% |

For all workloads, B and C are within 1.3% of each other. Their run ranges overlap, and that difference is smaller than the observed process variation. Against A, B/C are about 41–48% slower; the changed semantic work for local-slot metadata is consistent with that increase. This is a timing comparison, not a CPU-profile attribution.

## Historical comparison and discrepancy

Existing reports/raw files record:

| Locals | Original baseline | Prior optimized result | Latest historical result |
| ---: | ---: | ---: | ---: |
| 200 | 47.95 μs | 68.11 μs | 80.92 μs [67.36–114.46] |
| 500 | 127.02 μs | 181.26 μs | 182.36 μs [173.33–206.69] |

The historical 200-local process medians for the 68.11 μs result were `67.129, 67.328, 67.412, 68.002, 68.110, 68.178, 68.871 μs`. The latest report's raw medians were `94.257, 80.919, 67.859, 114.456, 67.769, 67.360, 85.648 μs`. The medians differ by 18.8%, but the ranges overlap and the exact rank test does not establish a difference (`p = 0.165`, two-sided). The current controlled C result is 71.645 μs with a 69.442–76.768 μs process range. It does not reproduce 80.92 μs as a stable result.

For 500 locals, the controlled current median (181.047 μs) is close to both historical optimized measurements (181.26 and 182.36 μs). For 200 locals, the controlled run is also near the historical 68.11 μs result; the much higher 80.92 μs is within the unusually broad latest historical range. No measured evidence ties that outlier to system load. The best-supported explanation for 68.1 versus 80.92 is measurement variability, with the different harness/warm-up/instrumentation limiting direct comparison. The available data does not support attributing it to a code change or background load.

Historical sources: [Regression optimization results](regression_optimization_results.md), [Optimization completion results](optimization_completion_results.md), [paired-after raw runs](regression_paired_after_raw.txt), and [completion raw runs](optimization_completion_raw.txt).

## Limits

The total-CPU and temperature APIs were unavailable, and historical runs did not record load, clock frequency, or temperature. The current controlled timing harness omitted allocation-hook instrumentation present in the historical benchmark, and it used a longer warm-up. The controlled A/B/C results are directly matched; small absolute differences between them and historical reports should not be over-interpreted. No implementation or runtime behavior was changed.
