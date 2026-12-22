# Native AOT Compiler Results

Measured 2026-12-22 on Windows with Visual Studio 18 (MSVC 19.52.37029), Release (`/O2`).
Each workload was run 7 times as a separate process comparing `rift <file>` (tree-walking
interpreter) against a standalone executable built with `rift build <file> -o <exe>`.
Medians include Windows process startup overhead (~4.5 ms).

## Before vs. after typed COW arrays

Initial native codegen boxed array elements and allocated a temporary `std::vector<RuntimeValue>`
per `indexGet`/`indexSet`, which made `int32_array_sort_256` slightly slower than the interpreter
(24.99 ms vs. 22.20 ms, 0.9x).

Adding `CowArray<T>` (intrusive non-atomic refcounting for `int[]`/`int32[]`, `int64[]`, and
`double[]`) plus zero-allocation 1D `indexGet1`/`indexSet1` reduced `int32_array_sort_256` to
4.52 ms and brought `int32_array_sort_1024` to 43.8x faster than the interpreter.

| Workload | Interpreter median | Native median | Speedup | Compile time | Output |
| --- | ---: | ---: | ---: | ---: | --- |
| `recursion_fib_28` | 271.47 ms | 6.64 ms | **40.9×** | 3,151 ms | Match |
| `int32_array_sort_1024` | 287.09 ms | 6.55 ms | **43.8×** | 3,157 ms | Match |
| `nested_int_loops_400x400` | 52.34 ms | 6.39 ms | **8.2×** | 3,203 ms | Match |
| `int32_array_sort_256` | 22.13 ms | 4.52 ms | **4.9×** | 3,320 ms | Match |
| `double_math_50000` | 19.69 ms | 4.95 ms | **4.0×** | 3,237 ms | Match |
| `string_build_5000` | 6.74 ms | 5.20 ms | **1.3×** | 3,306 ms | Match |

## Initial native numbers (before `CowArray<T>`)

| Workload | Interpreter median | Native median | Speedup |
| --- | ---: | ---: | ---: |
| `recursion_fib_28` | 265.31 ms | 6.10 ms | 43.5× |
| `nested_int_loops_400x400` | 52.08 ms | 5.95 ms | 8.8× |
| `double_math_50000` | 19.86 ms | 4.96 ms | 4.0× |
| `string_build_5000` | 6.06 ms | 4.53 ms | 1.3× |
| `int32_array_sort_256` | 22.20 ms | 24.99 ms | 0.9× |
