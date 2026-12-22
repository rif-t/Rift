# Local type views

Changed the interpreter's private `Variable.type` from an owning string to a
`std::string_view`. Declared types and statically inferred `auto` types now view
strings owned by the program or analysis result. Runtime-only inferred types
are retained by a per-call-frame pool. `validateValue` accepts a view, keeping
ordinary assignments from copying type strings.

The Release build and all 9 CTest targets passed. The added type-system case
checks `auto` values inferred from `any`, including `type_of` for scalar and
array values. Existing array copy-on-write tests still pass.

Seven independent Release processes measured 120 workloads. The final version
had 48 reliable wins, no non-overlapping timing regressions, and 72 overlapping
workloads. `Variable` shrank from 80 to 64 bytes; `CallFrame` gained an 8-byte
optional pool pointer. Allocation counts were unchanged except for a decrease
in the deep nested array workload (923 to 882). Five workloads reported fewer
allocated bytes; none reported more.

| Workload | Before | After |
| --- | ---: | ---: |
| `function calls (300 frames)` | 95.80 us (94.30–104.67) | 77.94 us (76.96–80.27) |
| `scope and variable lookup (250 frames)` | 137.45 us (136.40–151.68) | 105.47 us (105.13–112.65) |
| `many variables and expressions (200 locals)` | 107.03 us (105.86–112.05) | 95.04 us (94.32–104.16) |
| `deep nested array copies and writes (8 levels x 40)` | 66.87 us (66.37–67.70) | 62.77 us (62.07–63.93) |

An earlier variant interned every inferred type at runtime. It had 12 timing
wins and no timing regressions, but increased allocation counts in 24 array
workloads and bytes in 28 workloads. It was replaced with the static-type path
above. Raw captures for the final comparison and that intermediate variant are
[`baseline`](stage3_variable_type_view_baseline_raw.txt),
[`final`](stage3_variable_type_view_after2_raw.txt), and
[`intermediate`](stage3_variable_type_view_after_raw.txt).
