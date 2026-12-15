# Stage 0: Baseline and benchmark foundation

Measured on 2026-12-15 with Visual Studio 18, MSVC 19.52.37029, and Release.
All process comparisons use seven separate processes; each benchmark's own
reported median is based on seven samples.

## Baselines

- `task_baseline_raw.txt` was captured before source edits from the existing
  Release binary. Its build cache referenced MSVC 19.51, which had been removed
  from the machine.
- `stage0_paired_baseline_raw.txt` is a fresh build of the untouched `HEAD`
  source with the installed MSVC 19.52 compiler and no LTO. It is paired with
  `stage0_paired_after_raw.txt` for a same-compiler comparison.
- `stage0_lto_paired_baseline_raw.txt` and
  `stage0_lto_paired_after_raw.txt` compare the same source and compiler with
  LTO off and on, respectively.

The paired comparison of the no-LTO baseline and Stage 0 has overlapping
process-median ranges for all 107 shared workloads. Stage 0 changes the build
defaults and adds benchmarks; it does not change interpreter execution code.

## New end-to-end workloads

The no-LTO Stage 0 medians are the starting point for later stages:

| Workload | Median time | Allocations / run | Bytes / run |
| --- | ---: | ---: | ---: |
| Recursion (250 calls) | 152.160 μs | 314 | 15,880 |
| Nested integer loops (80 × 80) | 4.523 ms | 6,669 | 220,064 |
| Double math (500 iterations) | 300.200 μs | 571 | 22,496 |
| String building (300 appends) | 244.200 μs | 1,112 | 1,011,030 |
| int32 array fill, sum, and sort (128 items) | 7.196 ms | 8,845 | 310,103 |

Raw measurements are in `stage0_paired_after_raw.txt` and
`stage0_paired_baseline_raw.txt`.

## LTO result

`RIFT_ENABLE_LTO=ON` successfully enabled MSVC `/GL` and `/LTCG`. In seven
interleaved baseline/LTO process pairs, 8 of 107 shared workloads regressed
with non-overlapping process-median ranges; none improved reliably. The largest
clear regressions were array append (+8.6%), returning array arguments (+4.7%),
and empty function calls (+4.4%). LTO is therefore opt-in and disabled by
default with `RIFT_ENABLE_LTO=OFF`; when enabled, CMake checks compiler support
before setting `INTERPROCEDURAL_OPTIMIZATION` on `rift_core` and `rift`.

## Build checks

- The Visual Studio multi-configuration generator leaves `CMAKE_BUILD_TYPE`
  unset and builds Release when requested.
- A fresh Ninja single-configuration configure defaults `CMAKE_BUILD_TYPE` to
  Release when it is unset. Release builds and all 9 tests passed with both
  generators.
- The build cache originally pointed at a removed MSVC toolset. It was
  preserved at `build-pre-optimization-cache/`; the active `build/` directory
  was configured with the currently installed toolset.
