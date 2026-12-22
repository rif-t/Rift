# Per-function local slot metadata: reverted

This candidate removed type strings and const flags from each runtime local.
Call frames held only `RuntimeValue` slots and referenced a per-function vector
of type/const metadata. It preserved the runtime-inferred type for `auto`
initialized from `any`; the focused test and all nine Release CTest tests
passed.

The layout reduces active local storage from 80 bytes to 40 bytes per slot on
this MSVC build, with type/const metadata stored once per function. However,
seven-process Release measurements across 120 shared workloads found 9
non-overlapping wins, 28 regressions, and 83 overlaps. Prepared first execution
improved in several workloads, while ordinary `run(Program)` and semantic
analysis regressed; for example, prepared array execution improved 8%, but
semantic analysis of 500 locals regressed 4% and regular array execution
regressed 8%. The end-to-end regressions fail the stage gate, so the candidate
was reverted. Raw runs are in `stage3_slot_metadata_baseline_raw.txt` and
`stage3_slot_metadata_after_raw.txt`.
