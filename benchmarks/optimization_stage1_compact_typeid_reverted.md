# Compact enum TypeIds: reverted

This candidate encoded a scalar type and array depth in a 32-bit TypeId stored
on each expression, replacing runtime type-map lookups for array and
conditional expressions. It passed all nine Release CTest tests, including
checks for array and conditional type resolution. `Expression` remained 232
bytes.

Seven independent Release processes compared 120 shared workloads. The
candidate had no non-overlapping wins, 66 regressions, and 54 overlaps.
Semantic analysis of 500 locals regressed 16%, prepared arithmetic/variable
execution regressed 10%, and several array/function workloads also slowed.
Parsing type strings repeatedly and formatting TypeIds at runtime outweighed
the removed map lookups, so the candidate was reverted. Raw runs are in
`stage1_compact_typeid_baseline_raw.txt` and
`stage1_compact_typeid_after_raw.txt`.
