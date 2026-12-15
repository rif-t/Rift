# Direct interned expression TypeIds: reverted

This candidate interned each expression's resolved type and stored the TypeId
on its AST node, replacing runtime `AnalysisResult` lookups for array literals
and conditional expressions. The candidate passed all nine Release CTest tests.

Seven independent Release processes were compared before and after on 120
shared workloads. There were no non-overlapping wins, 14 non-overlapping
regressions, and 106 overlapping workloads. Regressions included array function
arguments (+36% median), nested expressions (+35%), semantic analysis of 500
locals (+44%), and prepared-program validation for arrays and function calls
(+21% and +24%). `Expression` remained 232 bytes because the added metadata fit
existing padding, so the AST object-size estimate did not change.

The interner adds a mutex-protected hash lookup for every resolved expression.
Since the runtime lookup savings did not offset that analysis cost, the code
was reverted. Raw runs are in `stage1_typeid_baseline_raw.txt` and
`stage1_typeid_after_raw.txt`.
