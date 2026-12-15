# Statement-level error location handling: reverted

This candidate removed the `try`/`catch` from each `Interpreter::evaluate`
call, tracked the active source expression, and decorated failures in a
statement-level catch. Exact location tests passed for leaf errors, parent
operator errors, and errors raised inside called functions; all nine Release
CTest tests passed.

Seven independent Release processes covered 120 shared workloads. The
candidate produced one non-overlapping win, 39 regressions, and 80 overlaps.
The sole win was large AST parsing, unrelated to evaluation. Prepared arithmetic
execution regressed 24% and prepared function/recursion execution regressed
27%; ordinary recursive calls and array workloads also regressed. The active
source tracking overhead outweighed removing the evaluator catches, so this
candidate was reverted. Raw output is in
`stage2_error_location_baseline_raw.txt` and
`stage2_error_location_after_raw.txt`.
