# Reverted: indexed control flow

I replaced `ExecutionFlow`'s target string with an active-loop index and tried
moving return values into `CallFrame`. The Release build and all 9 CTest tests
passed, including named outer-loop breaks and recursive returns. The change
was reverted after seven-process MSVC 19.52 measurements found regressions.

| Workload | Before | Indexed target | Change |
| --- | ---: | ---: | ---: |
| Scope and variable lookup (250 frames) | 216.206 μs (207.423–229.957) | 240.797 μs (235.525–257.116) | +11.4% |
| Prepared arrays and COW, 100 executions | 1.095 μs (1.070–1.117) | 1.151 μs (1.118–1.177) | +5.1% |
| Empty function calls (100 calls) | 41.260 μs (40.480–41.660) | 42.320 μs (41.860–47.080) | +2.6% |

The indexed-target trial also improved interpreter construction and destruction
from 15.98 ns (14.90–16.95) to 10.92 ns (10.84–12.14), but across 113 common
workloads it had three reliable regressions. Moving the return value into each
frame added a separate reliable slowdown: prepared arithmetic execution rose
from 642 ns (633–676) to 682 ns (677–1,019). The changes were not retained.

Raw seven-process output: [baseline](stage2_flow_baseline_raw.txt),
[indexed target](stage2_flow_index_only_raw.txt), and
[return-frame trial](stage2_flow_after_raw.txt).
