# Loop target depth cache reverted

Tested a 16-bit lexical loop-depth cache on resolved loop member expressions,
loop control calls, and `.limit` assignments. The runtime used the cached depth
to index `loopStates_` directly while keeping the existing flow representation.
The focused nested outer-loop `skip` test passed. The Release build succeeded and
all 9 CTest targets passed.

Compared seven independent processes before and after across 120 workloads.
There were 11 non-overlapping wins, 1 non-overlapping regression, and 108
overlapping workloads. The targeted `end-to-end loop member identifiers`
workload improved from a 73.40 us median (71.74–113.64 us range) to 69.02 us
(67.60–71.48 us). `end-to-end nested integer loops` and both loop-control-call
workloads had overlapping ranges.

`prepared 100 executions (arithmetic and variable access)` regressed from a
457 ns median (441–471 ns) to 482 ns (476–498 ns). The source change was
reverted under the no-regressions gate. `sizeof(Expression)` remained 232 bytes
and `sizeof(Statement)` remained 320 bytes. Raw runs are in
[`stage1_loop_depth_baseline_raw.txt`](stage1_loop_depth_baseline_raw.txt) and
[`stage1_loop_depth_after_raw.txt`](stage1_loop_depth_after_raw.txt).
