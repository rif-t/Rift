# Allocation-free integer width parsing

Integer range checks and value validation now recognize `int8` through
`int128` and `uint8` through `uint128` using `string_view` comparisons. The
existing public `integerFitsType` signature remains unchanged; uncommon or
noncanonical names still use the previous `stoi` behavior.

Seven independent Release processes were compared across 120 shared workloads.
There were 22 non-overlapping wins, no regressions, and 98 overlaps. The
end-to-end nested integer loop median fell from 3.771 ms (3.754–3.808) to
2.910 ms (2.890–3.129), a 22.8% reduction. Prepared subsequent arithmetic
fell from 640 ns/op (625–660) to 475 ns/op (460–513), a 25.8% reduction.
No allocation counts changed. All nine Release CTest tests passed, including
the integer-width overflow, underflow, and conversion cases. Raw runs are in
`stage2_integer_width_baseline_raw.txt` and
`stage2_integer_width_after_raw.txt`.
