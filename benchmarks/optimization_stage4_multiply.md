# UInt128 narrow multiply fast path

When both operands fit in one 64-bit limb, multiplication now uses `_umul128`
on MSVC x64 and native `unsigned __int128` where available. It returns both
halves of the product and keeps the existing overflow flag semantics: a
64-by-64-bit product always fits in 128 bits. Other targets retain the
portable path.

Seven independent Release processes compared 120 shared workloads. There were
3 non-overlapping wins, no regressions, and 117 overlaps. The narrow multiply
microbenchmark fell from 3.02 ns/op (3.01–3.22) to 2.77 ns/op (2.76–2.98), an
8.4% reduction. The full-width multiply and interpreter arithmetic workloads
overlapped; allocation counts were unchanged. All nine Release CTest tests
passed, including edge and randomized checks for the low/high product limbs.
Raw runs are in `stage4_multiply_baseline_raw.txt` and
`stage4_multiply_after_raw.txt`.
