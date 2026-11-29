# Optimization Package 2: runtime, AST, and memory findings

## Initial state

The previous optimization work had reduced, but not removed, regressions in
semantic analysis and empty `Interpreter::run()` calls. The latest checked-in
baseline report measured 200-local analysis at 47.95 μs and no-op runs at
1.105 μs. The existing `run(const Program&)` API validates the mutable program
on every invocation. Array arguments already pass shared copy-on-write handles.

The historical AST report is from an older source revision. On this checkout,
the large-AST benchmark verifies `sizeof(Expression) == 216` and
`sizeof(Statement) == 320`; these are the current values, not comparable to the
older 192/168-byte measurements without using the same source revision.

## Method

- Built the Release configuration with CMake and MSVC 19.51 using the Visual
  Studio 18 generator.
- Ran seven independent processes before and after the prepared-program change.
  Each process warms each workload and reports the median of seven
  `steady_clock` samples. Tables below report the median of those seven process
  medians and their min/max range.
- The benchmark counts ordinary `new`/`new[]` calls and requested bytes. It does
  not count aligned allocations, allocator metadata, or peak resident memory.
- WPR is installed and can capture CPU traces, but WPA/VS Profiler is not
  installed here, so sampled call stacks could not be analyzed. Time and
  allocation results are reported without claiming exclusive CPU attribution.
- The benchmark's allocation counter does not record allocation-size
  histograms. AST node counts, type sizes, and token text capacity are separate
  measurements, not total live-memory measurements.

Raw results: [before prepared execution](optimization_package_2_raw.txt) and
[after prepared execution](optimization_package_2_prepared_raw.txt). The second
file contains seven full process runs, each with seven timed samples per row.

## Phase A: runtime and semantic analysis

### Prepared-program execution

Added `prepareProgram(Program)` and `Interpreter::run(const PreparedProgram&)`.
The move-only prepared object owns the AST and its semantic metadata, exposes no
mutable AST access, and keeps the existing `run(const Program&)` validation
behavior unchanged. This gives callers an explicit way to validate once and
run the same program repeatedly. Moving a prepared object is covered by the
public API regression test.

| Empty `main`, repeated runs | Median time | Min–max | Allocations/run | Bytes/run |
| --- | ---: | ---: | ---: | ---: |
| `run(const Program&)` | 1,342.67 ns | 1,170–1,629 ns | 28 | 2,368 |
| `run(const PreparedProgram&)` | 26.00 ns | 24.67–32 ns | 0 | 0 |

Both rows are from the same post-change benchmark, with seven independent
processes. The prepared row is about 98% faster for this empty program and
removes 28 ordinary allocations per run. Preparation still performs semantic
validation once; the gain applies when the same prepared program is run more
than once. This is a narrow empty-main workload, so it does not predict the
speedup of programs whose execution dominates validation.

### Semantic-analysis measurements

The analyzer stores expression metadata, declaration slots, assignment slots,
scope slots, loop slots, and function slot counts in pointer-keyed hash maps.
The local-variable workload performs about five ordinary allocations per
local. The measurements scale close to linearly through 1,000 locals; they do
not point to a new scope-lookup algorithm problem. The remaining cost is the
metadata maps and their per-entry allocation work, plus the analyzer's symbol
and overload bookkeeping. No call-stack profile was available to split CPU
time between those operations.

| Locals | Median time | Min–max | Allocations | Allocated bytes |
| ---: | ---: | ---: | ---: | ---: |
| 10 | 5.05 μs | 4.89–5.16 μs | 90 | 8,928 |
| 50 | 18.19 μs | 18.02–19.28 μs | 295 | 30,663 |
| 100 | 35.37 μs | 35.01–36.95 μs | 549 | 64,429 |
| 200 | 66.74 μs | 66.21–68.03 μs | 1,050 | 97,004 |
| 500 | 173.13 μs | 172.37–175.33 μs | 2,554 | 215,970 |
| 1,000 | 367.03 μs | 361.49–370.31 μs | 5,058 | 442,382 |

Against the older original baseline, the 200-local and 500-local timings remain
about 39% and 36% higher. This package did not change analysis metadata
representation: combining or replacing these public side tables without
call-stack evidence and a measured trial would risk runtime lookup behavior for
an unproven gain. The prepared-program path avoids repeating the whole analysis
for repeated execution.

### Array arguments

The current argument path copies `RuntimeValue` handles and lets shared-pointer
COW preserve value semantics. No array-element copy occurs merely to pass an
array; a callee mutation detaches shared data. The before/after benchmark
medians were effectively unchanged: large array arguments were 578.27/578.73
μs, and mutating array arguments were 1,322.77/1,324.87 μs. Allocation counts
and bytes were identical in each pair. The move-based trial from the previous
investigation had also failed to show a reliable benefit, so no argument
ownership change was made. Existing nested-array COW regression coverage still
passes.

## Phase B: lexer, parser, AST, and memory

The large workload contains 3,000 declarations and expressions and 15,007
tokens. Its current measurements separate as follows:

| Stage | Median time | Min–max | Allocations | Allocated bytes |
| --- | ---: | ---: | ---: | ---: |
| Lexing | 1.522 ms | 1.475–1.658 ms | 26 | 3,985,720 |
| Parsing pre-tokenized input | 2.740 ms | 2.622–2.815 ms | 12,022 | 4,487,740 |
| Full lex + parse | 4.287 ms | 4.136–4.371 ms | 12,048 | 8,473,460 |
| AST traversal | 21.7 μs | 21.5–23.3 μs | 0 | 0 |

The lexer row includes construction of the source-owning `Lexer`; the parser
row reuses tokens created before its allocation window. The allocation counts
sum exactly for the combined row. The parser constructs each expression and
declaration through individual owning pointers, which accounts for thousands
of node allocations. Current node object-size estimate is 1,608,000 bytes for
the 3,000 statements and 3,000 expressions, excluding strings, nested vectors,
allocator overhead, and other AST nodes. Token strings have 225,105 bytes of
combined capacity in this workload; this is capacity, not a measure of
duplicate identifier bytes.

The measurements show parsing is slower than lexing and has many more
allocations. They do not establish that arena allocation improves total parse
time or memory. `Program` currently owns nested `unique_ptr` trees and exposes
the AST through public C++ headers. An arena would need to preserve
non-trivial destruction, move ownership, pointer stability, and container
allocation behavior; changing the current owning pointers is a broad public API
change. No arena was added without a safe prototype and comparative result.

The wide `Statement` and `Expression` layouts contain fields used by different
node kinds. A tagged/variant redesign could reduce per-node storage, but the
current public AST fields are directly used by parser, analyzer, interpreter,
and consumers. Object size alone does not show a runtime win, so no compact AST
rewrite was made.

Identifier interning was also rejected. The measured source uses mostly short,
unique generated names; it is not representative of repeated long identifiers,
and the current measurements do not show how much token and AST string storage
is duplicate. Adding a compilation-context lifetime and symbol IDs without a
representative workload would move allocations without proving a total win.

## Changes, rejected work, and verification

- Implemented the opt-in prepared-program API; existing `run(Program)` still
  validates on each call.
- Split the large-AST benchmark into lexing, parsing, and traversal, reported
  token counts/capacity, and added prepared no-op execution.
- Rejected another semantic metadata rewrite, array move-passing, AST arenas,
  compact AST changes, and identifier interning because the available evidence
  did not prove a safe overall improvement.
- Release build succeeded; CTest passed 9/9 targets. The module-loader API test
  prepares, moves, and executes the same program twice.
- `git diff --check` passed. No remote push was performed.

Implementation commit: `1733b66216eec714d9ed5d2333a49c9aece2b77c`.

## Remaining limits

The main remaining costs are semantic metadata construction for programs run
through the compatibility API and AST/parser allocation volume. Prepared
programs address repeated validation when callers can transfer ownership.
There is no peak-RSS measurement, allocation-size histogram, CPU call-stack
profile, or representative repeated-identifier interning benchmark in this
report. Those are needed before selecting an arena, compact AST, or symbol table
change.
