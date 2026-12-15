# Built-in fast expression TypeIds: reverted

This candidate stored a direct TypeId on each expression and replaced runtime
type-map lookups for array literals and conditional expressions. Built-in
scalar names used static strings; only compound names were interned. The API
test covered array and conditional TypeIds, and all nine Release CTest tests
passed.

Seven independent Release processes measured 120 shared workloads. The final
refinement showed 6 non-overlapping wins, 2 regressions, and 112 overlaps. The
wins included a 11.7% reduction in prepared first arithmetic execution, but
short regular runs of two and five executions regressed 3.6% and 3.7% due to
the added analysis work. Since those ranges were disjoint, this candidate was
reverted. Raw runs are in `stage1_typeid2_baseline_raw.txt` and
`stage1_typeid2_after_raw.txt`.
