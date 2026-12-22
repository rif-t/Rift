# Optimization Summary

Baseline vs. current Release measurements on Windows with Visual Studio 18,
MSVC 19.52.37029, LTO off (`RIFT_ENABLE_LTO=OFF`). All comparisons use seven
independent benchmark processes; each benchmark line reports the median of seven
samples per process.

- Baseline raw capture: [`stage0_paired_after_raw.txt`](stage0_paired_after_raw.txt) (commit `82991c6`)
- Current raw capture: [`stage5_closure_baseline_raw.txt`](stage5_closure_baseline_raw.txt) (commit `32e616e`)
- Overall across 112 shared workloads: **78 non-overlapping wins, 1 regression, 33 overlapping**

## Key type sizes

| Type | Stage 0 baseline | Current (`32e616e`) |
| --- | ---: | ---: |
| `RuntimeValue` | 40 bytes | 40 bytes |
| `Expression` | 216 bytes | 232 bytes |
| `Statement` | 320 bytes | 320 bytes |
| `WideInteger` | 24 bytes | 24 bytes |
| `Decimal` | 24 bytes | 24 bytes |
| `Interpreter::Variable` | 80 bytes | 64 bytes |

## Selected end-to-end and core workloads

| Workload | Baseline median | Current median | Change | Status | Allocs / run | Bytes / run |
| --- | ---: | ---: | ---: | --- | --- | --- |
| `UInt128 decimal formatting` | 412.8 ns | 88.0 ns | -78.7% | Win | 1 → 1 | 48 → 48 |
| `end-to-end string building (300 appends)` | 244.3 µs | 84.8 µs | -65.3% | Win | 1,112 → 378 | 1,011,030 → 22,528 |
| `function calls with 8 parameters (500 calls)` | 1.447 ms | 535.3 µs | -63.0% | Win | 1,128 → 628 | 186,720 → 26,720 |
| `arithmetic plus recursion (250 frames)` | 266.8 µs | 103.2 µs | -61.3% | Win | 325 → 74 | 26,688 → 6,608 |
| `scope and variable lookup (250 frames)` | 264.9 µs | 105.7 µs | -60.1% | Win | 328 → 77 | 26,784 → 6,704 |
| `function calls (300 frames)` | 187.1 µs | 77.8 µs | -58.4% | Win | 364 → 63 | 17,880 → 5,840 |
| `int64 arithmetic (10,000 iterations)` | 7.053 ms | 3.009 ms | -57.3% | Win | 10,068 → 10,068 | 325,328 → 325,328 |
| `end-to-end nested integer loops (80 × 80)` | 4.547 ms | 1.940 ms | -57.3% | Win | 6,669 → 6,669 | 220,064 → 220,064 |
| `int128 arithmetic (10,000 iterations)` | 7.116 ms | 3.039 ms | -57.3% | Win | 10,068 → 10,068 | 325,328 → 325,328 |
| `int32 arithmetic (10,000 iterations)` | 7.000 ms | 3.009 ms | -57.0% | Win | 10,068 → 10,068 | 325,328 → 325,328 |
| `end-to-end recursion (250 calls)` | 152.3 µs | 65.5 µs | -57.0% | Win | 314 → 63 | 15,880 → 5,840 |
| `local reads and writes (10,000 iterations)` | 5.722 ms | 2.553 ms | -55.4% | Win | 10,066 → 10,066 | 325,184 → 325,184 |
| `string concatenation (150 steps)` | 147.2 µs | 75.3 µs | -48.9% | Win | 668 → 375 | 92,624 → 58,016 |
| `end-to-end double math (500 iterations)` | 302.3 µs | 157.6 µs | -47.9% | Win | 571 → 571 | 22,496 → 22,496 |
| `empty function calls (100 calls)` | 45.8 µs | 25.3 µs | -44.8% | Win | 171 → 171 | 8,856 → 8,856 |
| `end-to-end int32 array fill, sum, and sort (128 items)` | 7.206 ms | 4.515 ms | -37.3% | Win | 8,845 → 8,845 | 310,103 → 310,103 |
| `UInt128 narrow multiply` | 3.0 ns | 2.8 ns | -9.4% | Win | 0 → 0 | 0 → 0 |
| `interpreter construction and destruction` | 14.3 ns | 15.9 ns | +11.2% | Regression | 0 → 0 | 0 → 0 |

## Workloads added after Stage 0 baseline

| Workload | Current median |
| --- | ---: |
| `end-to-end append builtin (300 items)` | 174.1 µs |
| `end-to-end integer to float/double/decimal conversions (100 iterations)` | 48.2 µs |
| `end-to-end loop control calls (100 loops)` | 46.8 µs |
| `end-to-end loop member identifiers (100 loops)` | 55.9 µs |
| `end-to-end std.types builtin dispatch (100 loops)` | 96.1 µs |
| `prepared loop control calls (100 loops)` | 42.2 µs |
| `prepared loop member identifiers (100 loops)` | 48.3 µs |
| `prepared std.types builtin dispatch (100 loops)` | 89.5 µs |

## Kept changes

- **Stage 0 (`82991c6`)**: Default `CMAKE_BUILD_TYPE=Release` for single-config generators, opt-in `RIFT_ENABLE_LTO` (OFF by default), Stage 0 end-to-end benchmarks, and [`profile_baseline.md`](profile_baseline.md) (workload hotspots; sampling profiler was blocked by host policy).
- **Stage 1**:
  - `52d3fb1` — Operator enums ([`optimization_stage1_operators.md`](optimization_stage1_operators.md))
  - `b115ef6` — Resolved builtin calls ([`optimization_stage1_builtins.md`](optimization_stage1_builtins.md))
  - `8d28fd4` — Resolved loop member identifiers ([`optimization_stage1_loop_members.md`](optimization_stage1_loop_members.md))
  - `8b4e6bd` — Cached resolved `Function*` pointers ([`optimization_stage1_function_pointer.md`](optimization_stage1_function_pointer.md))
  - `cb8afba` — Cached local slots on expressions ([`optimization_stage1_local_slots.md`](optimization_stage1_local_slots.md))
- **Stage 2**:
  - `aa702e0` — Direct `int` → float/double/decimal conversions ([`optimization_stage2_conversions.md`](optimization_stage2_conversions.md))
  - `86c4a08` — String buffer reuse and move concatenation ([`optimization_stage2_strings.md`](optimization_stage2_strings.md))
  - `51bd34d` — Reused call argument buffers ([`optimization_stage2_call_arguments.md`](optimization_stage2_call_arguments.md))
  - `153d2bf` — Allocation-free integer width parsing ([`optimization_stage2_integer_width.md`](optimization_stage2_integer_width.md))
- **Stage 3**:
  - `32e616e` — `Variable::type` as `std::string_view` with per-frame runtime pool ([`optimization_stage3_variable_type_view.md`](optimization_stage3_variable_type_view.md))
- **Stage 4**:
  - `d99df19` — `UInt128::divide` fast path via `_udiv128` / `unsigned __int128` ([`optimization_stage4_divide.md`](optimization_stage4_divide.md))
  - `1e65a1a` — Narrow `UInt128` multiply fast path via `_umul128` / `unsigned __int128` ([`optimization_stage4_multiply.md`](optimization_stage4_multiply.md))
  - `38405eb` — 64-bit integer arithmetic/comparison fast paths ([`optimization_stage4_integer_fastpath.md`](optimization_stage4_integer_fastpath.md))

## Attempted and reverted changes

- `RIFT_ENABLE_LTO=ON` default — 8 regressions, 0 wins; kept opt-in (`OFF`).
- `6996269` — Direct interned expression `TypeId`s ([`optimization_stage1_typeids_reverted.md`](optimization_stage1_typeids_reverted.md)).
- `b2077a7` — Built-in fast expression `TypeId`s ([`optimization_stage1_typeids_fast_reverted.md`](optimization_stage1_typeids_fast_reverted.md)).
- `a91d5fb` — Compact enum `TypeId`s ([`optimization_stage1_compact_typeid_reverted.md`](optimization_stage1_compact_typeid_reverted.md)).
- `b18e59c` — Direct declaration and function slot cache ([`optimization_stage1_decl_slots_reverted.md`](optimization_stage1_decl_slots_reverted.md)).
- `5baad40` — Loop target depth cache ([`optimization_stage1_loop_depth_reverted.md`](optimization_stage1_loop_depth_reverted.md)).
- `45c1c3f` — Borrowed operands ([`optimization_reverted_borrowed_operands.md`](optimization_reverted_borrowed_operands.md)).
- `2471f35` — Indexed `ExecutionFlow` ([`optimization_reverted_control_flow.md`](optimization_reverted_control_flow.md)).
- `bebc310` — Statement-level error location handling ([`optimization_stage2_error_locations_reverted.md`](optimization_stage2_error_locations_reverted.md)).
- `0b20c30` — Per-function local slot metadata ([`optimization_stage3_slot_metadata_reverted.md`](optimization_stage3_slot_metadata_reverted.md)).

## Remaining interpreter items (superseded by native AOT compiler work)

- Typed array specialization and intrusive non-atomic refcounting for `RuntimeArray`.
- Shrinking AST nodes (`Expression`/`Statement`) with bump arena allocation and interned identifiers.
- Shrinking `RuntimeValue` from 40 bytes toward 16 bytes.
- Stage 5 closure compilation / bytecode VM comparison (the user requested full native PC code generation instead of bytecode).

## Native AOT compiler results

See [`native_compiler_results.md`](native_compiler_results.md) for standalone native executable
benchmarks (`43.8×` on `int32_array_sort_1024`, `40.9×` on `recursion_fib_28`, `8.2×` on
`nested_int_loops_400x400`, including ~4.5 ms Windows process startup).
