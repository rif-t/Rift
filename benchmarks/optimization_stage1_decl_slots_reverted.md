# Direct declaration and function slot cache: reverted

This candidate stored each declaration's first local slot and each function's
local slot count on the AST, avoiding two `AnalysisResult` map lookups during
execution. The baseline was captured before editing, then seven independent
Release processes were run for both revisions on the same machine. Full raw
output is in `stage1_decl_slot_baseline_raw.txt` and
`stage1_decl_slot_after_raw.txt`.

Across 120 shared workloads, only one showed a non-overlapping timing win, nine
showed non-overlapping regressions, and 110 overlapped. The regressions included
recursive arithmetic, end-to-end recursion, int128 arithmetic, and five
prepared loop execution counts. The lone win was the no-op prepared run. The
candidate passed all nine Release CTest tests, but the measured regressions
make the cache a net loss, so its code was reverted.

The candidate also added one `size_t` to each `VariableDeclaration` and
`Function`. The existing benchmark's AST object-size estimate excludes the
separately allocated declaration objects, so it did not account for that
additional storage.
