# Spike S3: one execution path for .nac (bytecode versus generated C++)

Status: measured on one desktop, headless, Linux x86-64. Date 2026-12-15.
Branch `spike-s3-lang` (base `17ed14f`, code commits `25a8a6d`..`5ea3bdb`).
Code: `spikes/s3-lang/`. Raw output of every benchmark round: `docs/spikes/s3-lang-raw.txt`.
Decision record: `docs/decisions/0008-nac-bytecode-execution-path.md` (Proposed).

## 1. Question

Proposal §2.1 (table row "Bindings") and §9.2 choose one execution path: `.nac`
bindings are compiled to bytecode and interpreted the same way in dev and in
release, instead of generating C++ for release. This spike asks whether that
path is fast and small enough, and whether the language is simple enough for an
AI model to write correctly (§21, KPI of at least 80 % compiling on the first try).

Budgets the spike checks (proposal §22 unless noted):

- Binding updates: "unos miles de evaluaciones por frame cuestan <0.1 ms" (§9.2, objective S3).
- Memory: at most 96 B per node (§9.3, §22).
- Edit `.nac` to visible: at most 200 ms on desktop (§20 table, §22).
- Cold start "hola mundo": at most 120 ms on desktop (§22). Not measured here, see §9.

## 2. Answer

- Binding updates: a frame that changes 1,000 bindings costs 38.2 us (set B median)
  and 23.9 us (set A), which is 38 ns and 24 ns per evaluation. One update of a
  Switch's `checked` slot, which re-evaluates two bindings, costs 98 ns in the VM and
  2.8 ns in hand-written C++ (set B). The VM is about 35 times slower per update.
- Memory: 71.0 B of live data per node, under the 96 B budget. Hand-written C++ uses
  62.0 B per node. Vector capacity brings the VM to 116 B per node, and the RSS
  delta to 160 B per node. The budget holds only if it counts live bytes.
- Dev loop: parse, check and compile of a 5,008-line file takes 18.2 ms warm
  (set B median) and 26.8 ms cold. Set A gives 7.3 ms and 11.7 ms. The budget is 200 ms.
- Startup: loading and verifying a precompiled blob of the 5,008-line file takes
  1.03 ms, against 28.1 ms to compile it from source (set B). For the 1,100-byte
  Switch example the figures are 0.048 ms and 0.316 ms.
- Robustness: a 10-minute libFuzzer run found a real stack overflow in the checker,
  caused by an unbounded operator chain. It is fixed, and a 600 s rerun and a
  60 s rerun both exit clean (section 7).

Verdict: the single bytecode path meets every desktop budget with margin except one
condition. The §9.2 frame target depends on how many bindings change in a frame. On
this machine the measured rate reaches 0.1 ms at about 2,600 (set B) to 4,200
(set A) changed bindings per frame. Only 1,000 were measured (section 6.5).

## 3. Method

- Implementation: parser and lexer, checker, slot layout, bytecode compiler,
  stack VM, blob format with verifier, benchmark driver, tests and a fuzz target.
  See section 5 for the grammar.
- Hand-written reference: `spikes/s3-lang/bench/handwritten.hxx` holds a C++
  equivalent of the Switch (`HwSwitch`), of the row (`HwRow`) and of the keyed diff.
  Inline asm barriers keep the optimizer from deleting the hand-written loops. A first
  run without them measured 0.159 ns per update, which is an optimized-away loop, and
  those results were discarded.
- Each mode runs as its own process. Set B ran 11 rounds, set A 7 rounds and
  replicate C 7 rounds. The reported statistic is the median over rounds, with the
  min and max in parentheses. The compile figures come from five repetitions in one
  process: run 0 is cold (first call in the process) and runs 1 to 4 are warm.
- Medians were computed from the raw files with a short script
  (`build/scratch-s3/median.py`, not committed). Every raw line is in
  `docs/spikes/s3-lang-raw.txt`, with the worktree path replaced by `<worktree>`.
- The round driver script was not kept, so the order of modes within a round is not
  reproduced. Each mode's command and arguments are exact (section 6.1).
- Build: Release, `-O3 -DNDEBUG -std=c++20 -Wall -Wextra -fno-exceptions -fno-rtti`
  with GCC 16.2.1. Libraries from Conan: tl-expected 1.2.0 and Catch2 3.16.1.
- Headless: `DISPLAY` and `WAYLAND_DISPLAY` were unset in every command. No window was
  opened. Every build and run went through `~/.local/bin/nacar-capped`, a user systemd
  scope, and builds used `-j 2`. The GPU was recorded (vulkaninfo) and not used.

### Machine and versions

| Item | Value |
|------|-------|
| CPU | AMD Ryzen 7 5825U with Radeon Graphics, 8 cores, 16 threads, one socket |
| Caches | L2 4 MiB (8 instances), L3 16 MiB |
| RAM | 30 GiB |
| GPU | AMD Radeon Graphics (RADV RENOIR), Vulkan API 1.4.354. Recorded only |
| OS | Linux 6.18.63-2-lts |
| Compiler for measurements | GCC 16.2.1 |
| Compiler for fuzzing | clang 23.1.5 |
| Build tools | CMake 3.31.6, Conan 2.30.0, Ninja 1.13.2 |
| Scripts | Python 3.14.10, used only to compute medians |
| Libraries | tl-expected 1.2.0, Catch2 3.16.1 (Conan) |

The machine facts were captured into `machine.txt` in each set directory (`lscpu`,
`free -g`, a vulkaninfo excerpt). The exact capture command was not saved.

### Load caveat

The machine was shared with other agents' processes during the runs, so the timings
are noisy. Noise only makes them slower, so medians are the right statistic, and the
ranges show the spread.

| Set | Directory | Rounds | Load | Role |
|-----|-----------|--------|------|------|
| B | `build/scratch-s3/bench-final11` | 11 | 1-min load 20.5 to 21.9 (`loadavg.txt`) | headline |
| A | `build/scratch-s3/bench` | 7 | 7.9 / 9.3 / 6.5 at the snapshot (`machine.txt`) | cross-check |
| C | `build/scratch-s3/bench-final` | 7 | not logged. Its `machine.txt` is byte-identical to set A's | replicate, unknown load |

The VM and runtime sources did not change between sets A and B. Commit `5ea3bdb`
touched only `ast.hxx`, `parser.cc` and `parser-test.cc`, so the differences between
A and B are load, plus the parser's depth check, which sits outside the hot path. The
VM:hand ratio is 35x in both A and B, because both moved together. Set C is slower
and noisier still. Its binding ratio is 22x, and its values are shown without being
used in the conclusions.

## 4. What was built

- `src/syntax/`: lexer, parser with `Result` errors carrying line and column, and
  diagnostic codes (`ErrorCode`).
- `src/check/`: catalog of items, nodes, records and theme tokens, and the type
  checker. It lays out slots per template.
- `src/compile/`: bytecode (`Instruction` is 8 bytes: a `uint8` opcode and a `uint32`
  operand), the compiler, and the `S3BC` blob format v1 with a verifier.
- `src/runtime/`: dirty propagation level by level, equality cut-off, `two-way`
  bindings as slot aliasing, and keyed repeater diff with a longest increasing
  subsequence for move counts.
- `tests/`: 45 test cases, 151 assertions.
- `bench/`, `fuzz/`, `tools/s3-nac.cc`, `examples/switch.nac` (the proposal's §8 Switch,
  adapted to the subset: an import line, `checked <=> root.checked`,
  `onToggled: root.toggled(root.checked)`, a nested track and knob, and
  `when !root.enabled`).

## 5. Grammar

EBNF of the implemented subset, transcribed from `src/syntax/parser.cc` and
`src/syntax/lexer.cc`. Terminals are in double quotes. `{ }` means repetition, `[ ]`
optional, `( )` grouping and `|` alternatives.

```ebnf
file         = { importDecl | declaration } ;
importDecl   = "import" path "{" [ name { "," name } [ "," ] ] "}" ;
declaration  = [ "export" ] ( "component" | "state" ) name "{" { member } "}" ;

member       = [ qualifier ] "property" name ":" name [ "=" expr ]
             | "callback" name params
             | "action" name params
             | "model" name ":" name "by" name
             | "animate" name "with" expr
             | "when" expr "{" { member } "}"
             | "for" name "in" name "{" { member } "}"
             | "id" ":" name
             | name ":" expr
             | name "<=>" path
             | name "{" { member } "}" ;
qualifier    = "in" | "out" | "inout" | "private" ;
params       = "(" [ name ":" name { "," name ":" name } [ "," ] ] ")" ;

expr         = orExpr [ "?" expr ":" expr ] ;
orExpr       = andExpr { "||" andExpr } ;
andExpr      = eqExpr { "&&" eqExpr } ;
eqExpr       = relExpr { ( "==" | "!=" ) relExpr } ;
relExpr      = addExpr { ( "<" | "<=" | ">" | ">=" ) addExpr } ;
addExpr      = mulExpr { ( "+" | "-" ) mulExpr } ;
mulExpr      = unary { ( "*" | "/" ) unary } ;
unary        = ( "!" | "-" ) unary | primary ;
primary      = number | string | "true" | "false"
             | "(" expr ")"
             | path [ "(" [ expr { "," expr } [ "," ] ] ")" ] ;

path         = name { "." name } ;
name         = letter { letter | digit } ;
number       = digit { digit } [ "." digit { digit } ] [ "dp" | "ms" | "s" ] ;
string       = '"' { character | '\"' | '\\' } '"' ;
comment      = "//" { character } line-end ;
letter       = "a".."z" | "A".."Z" | "_" ;
digit        = "0".."9" ;
```

Notes on the grammar:

- Reserved words, which `identifier()` refuses as names: `import export component state
  property in out inout private callback action model by when for animate with true
  false`. `root`, `id` and the theme names are not reserved.
- Member keywords are matched before names, so a binding cannot be called `when`.
- `expr` has six binary levels, all left-associative. The ternary is right-associative
  and its branches are full expressions.
- A number followed by any letters other than `dp`, `ms` or `s` is an `unknownUnit`
  error. The checker normalizes `s` to `ms`.
- Strings have two escapes, `\"` and `\\`, and cannot span lines.
- Nesting is limited to 96 levels (`MAX_DEPTH`) for members, parentheses, ternaries,
  unary chains and binary chains. The limit was added after fuzzing (section 7).
- Binding, two-way and child names skip the reserved-word check in the parser. The
  checker rejects them as unknown properties or types. A probe with `true: 1` gives
  `error: unknown property 'true'` at 2:3, from the checker and not the parser.
- Not in the subset: `tr()`, previews, `test` blocks, CST and the `.nac.hxx` header
  generation of §9. `state` declarations parse and are validated, with no runtime
  effect.

## 6. Measurements

### 6.1 Exact commands

All commands run from the worktree root. `s3-bench` is
`build/scratch-s3/b-release/s3-bench`, built with the configuration in section 12.
Setup steps ran once. `generate` created the 5,008-line file, and a second run was
checked to reproduce it byte for byte. The `write-blob` calls are shown in the form
the binary's usage takes. Their exact invocations were not logged, but the blob
sizes match the sizes printed by `startup-load`.

```sh
build/scratch-s3/b-release/s3-bench generate 500 build/scratch-s3/bench-final11/large.nac
build/scratch-s3/b-release/s3-bench write-blob spikes/s3-lang/examples/switch.nac build/scratch-s3/bench-final11/switch.bin
build/scratch-s3/b-release/s3-bench write-blob build/scratch-s3/bench-final11/large.nac build/scratch-s3/bench-final11/large.bin

build/scratch-s3/b-release/s3-bench binding 2000000
build/scratch-s3/b-release/s3-bench memory 10000
build/scratch-s3/b-release/s3-bench list 10000 4
build/scratch-s3/b-release/s3-bench frame build/scratch-s3/bench-final11/large.nac 20000
build/scratch-s3/b-release/s3-bench compile build/scratch-s3/bench-final11/large.nac 5
build/scratch-s3/b-release/s3-bench startup-compile spikes/s3-lang/examples/switch.nac
build/scratch-s3/b-release/s3-bench startup-compile build/scratch-s3/bench-final11/large.nac
build/scratch-s3/b-release/s3-bench startup-load build/scratch-s3/bench-final11/switch.bin
build/scratch-s3/b-release/s3-bench startup-load build/scratch-s3/bench-final11/large.bin
```

Set A used `build/scratch-s3/bench/large.nac` and the same arguments. The two copies
are byte-identical (checked with `cmp`).

Meaning of the fields: `ns_per_update` is the mean over the iteration count;
`evaluations_per_update` counts binding evaluations per update; `bytes_per_node_live`
is the size-based total of live storage divided by the node count; `bytes_capacity`
is the allocated capacity; `rss_delta_per_node` is the change in resident memory per node.

### 6.2 Binding update (flip one Switch's `checked` and flush)

Command: `s3-bench binding 2000000`. Each update re-evaluates 2 bindings.

Raw, set B round 1:

```
bench=binding impl=vm iterations=2000000 ns_per_update=231.619 evaluations_per_update=2.000
bench=binding impl=handwritten iterations=2000000 ns_per_update=6.779
```

| Impl | Set B (n=11) | Set A (n=7) | Replicate C (n=7) |
|------|--------------|-------------|-------------------|
| VM | 98.195 ns (83.136 to 231.619) | 58.544 ns (53.572 to 68.323) | 135.317 ns (103.598 to 301.678) |
| Hand-written | 2.776 ns (2.186 to 6.779) | 1.661 ns (1.527 to 1.928) | 6.149 ns (2.716 to 9.609) |
| Ratio | 35.4x | 35.3x | 22.0x |

Evaluations per update were exactly 2.000 in every round of every set.

### 6.3 Memory per node

Command: `s3-bench memory 10000`. It builds 10,000 Switch instances with 4 nodes each
(root, Toggle, track Rect and knob Rect).

Raw, set B round 1:

```
bench=memory impl=vm instances=10000 nodes=40000 bytes_capacity=4653056 bytes_live=2840000 bytes_per_node_live=71.000 bytes_per_node_capacity=116.326 rss_delta_per_node=159.949
bench=memory impl=handwritten instances=10000 nodes=40000 bytes_live=2480000 bytes_per_node_live=62.000 rss_delta_per_node=62.054 sizeof_switch=248
```

| Measure | VM set B | VM set A | Hand-written |
|---------|----------|----------|--------------|
| Live bytes per node | 71.000 | 71.000 | 62.000 (`sizeof` 248 per instance) |
| Capacity per node | 116.326 | 116.326 | not applicable |
| RSS delta per node | 159.949 | 159.846 | 62.054 |

The live figure is identical in all 11 rounds of set B, in all 7 of set A and in all
7 of replicate C. The 96 B budget is met for live bytes only. Capacity comes from
vector doubling, and the RSS figure adds allocator overhead on top.

### 6.4 Keyed list of 10,000 rows

Command: `s3-bench list 10000 4`. The row template is a `Rect` inside a repeater over
`ThreadLine` records. Its synthetic root Item adds a second node, so each row is two
nodes, with 18 slots: 6 root Item properties, 8 Rect properties and 4 record fields.
The benchmark runs four diff rounds. Each round removes 100 rows and inserts 100 new
ones, and even rounds also rotate the order by one row. The last round therefore has
no moves, which is why `last_moved` is 0. It then runs 200,000 single-row updates,
each flipping `checked` and re-evaluating one binding.

Raw, set B round 1:

```
bench=list impl=vm phase=initial rows=10000 ns=9315732 inserted=10000 fields=18 stride=4
bench=list impl=vm phase=diff rows=10000 rounds=4 ns_per_diff=4165206 last_moved=0
bench=list impl=vm phase=row-update updates=200000 ns_per_update=398.527 evaluations_per_update=1.000
bench=list impl=vm phase=memory rows=10000 bytes_capacity=2938192 bytes_live=1863316 bytes_per_row_live=186.332
bench=list impl=handwritten phase=diff rows=10000 rounds=4 ns_per_diff=4655146
bench=list impl=handwritten phase=row-update updates=200000 ns_per_update=8.862
bench=list impl=handwritten phase=memory rows=10000 bytes_live=1440000 bytes_per_row_live=144.000 sizeof_row=144
```

| Phase | VM set B | VM set A | Hand set B | Hand set A |
|-------|----------|----------|------------|------------|
| Initial insert, 10,000 rows | 6.016 ms (5.619 to 13.029) | not extracted | not applicable | not applicable |
| Diff, 4 rounds (`ns_per_diff`) | 1.666 ms (1.599 to 4.165) | 0.731 ms (0.681 to 0.897) | 2.023 ms (1.927 to 4.702) | 0.894 ms (0.844 to 1.018) |
| Row update | 151.700 ns (127.107 to 473.474) | 64.912 ns (61.080 to 82.018) | 7.777 ns (6.955 to 8.862) | 4.149 ns (3.984 to 4.812) |
| Live bytes per row | 186.332 | 186.332 | 144.000 | not extracted |

Last-moved count was 0 in every set B round. The hand-written diff is a separate
implementation (an `unordered_map` and a rebuilt vector on each call), so the diff
rows compare two implementations, not one algorithm measured two ways. Live bytes
per node for the row are 186.332 / 2 = 93.2 B, under 96 B.

### 6.5 Frame: 1,000 changed bindings

Command: `s3-bench frame build/scratch-s3/bench-final11/large.nac 20000`. The file has
500 children and 3,000 bindings. Each frame re-evaluates 1,000 of them.

Raw, set B round 1:

```
bench=frame file=<worktree>/build/scratch-s3/bench-final11/large.nac bindings=3000 iterations=20000 ns_per_frame=51702 evaluations_per_frame=1000.0 ns_per_evaluation=51.705
```

| Measure | Set B (n=11) | Set A (n=7) | Replicate C (n=7) |
|---------|--------------|-------------|-------------------|
| Time per frame | 38.190 us (27.850 to 51.702) | 23.923 us (21.458 to 26.134) | 61.660 us (42.595 to 99.674) |
| Time per evaluation | 38.192 ns | 23.924 ns | 61.663 ns |

Interpretation, with the limit stated plainly. The §9.2 objective holds for 1,000
changed bindings, with a margin of 2.6x to 4.2x against 0.1 ms in sets A and B.
Dividing 0.1 ms by the per-evaluation cost gives the break-even count: about 2,600
changed bindings per frame in set B, about 4,200 in set A and about 1,600 in
replicate C. These are extrapolations. Frames above 1,000 changed bindings were not
measured. If all 3,000 bindings changed, the extrapolation is 115 us (set B) and 72 us
(set A). The proposal's "unos miles" (a few thousand) therefore sits at or past the
edge on this machine under this load.

### 6.6 Parse, check and compile of the 5,008-line file

Command: `s3-bench compile build/scratch-s3/bench-final11/large.nac 5`. The file has
5,008 lines and 151,559 bytes. Each repetition runs the whole pipeline from source
text, so every edit is a full recompile. Incremental compilation was not built.

Raw, set B repetitions 0 and 1:

```
bench=compile run=0 lines=5008 parse_ns=45024828 check_ns=12400817 compile_ns=5583472 parse_check_compile_ns=63009117 dev_loop_ns=63108555
bench=compile run=1 lines=5008 parse_ns=28241330 check_ns=11986324 compile_ns=1057971 parse_check_compile_ns=41285625 dev_loop_ns=41383941
```

| Stage (median, min to max) | Set B warm (n=44) | Set B cold (n=11) | Set A warm (n=28) | Set A cold (n=7) |
|----------------------------|-------------------|-------------------|-------------------|------------------|
| Parse | 12.671 ms (6.165 to 32.951) | 20.223 ms | 4.830 ms | 8.691 ms |
| Check | 4.442 ms | 5.422 ms | 1.896 ms | 2.408 ms |
| Compile | 1.001 ms | 1.365 ms | 0.393 ms | 0.598 ms |
| Parse + check + compile | 18.137 ms (9.235 to 42.542) | 26.752 ms (16.447 to 63.009) | 7.282 ms (6.283 to 13.142) | 11.604 ms (10.573 to 13.697) |
| Dev loop as printed (`dev_loop_ns`) | 18.230 ms (9.296 to 42.642) | 26.839 ms | 7.329 ms (6.325 to 13.196) | 11.656 ms |

The printed `dev_loop_ns` is the bench's own end-to-end figure. It differs from the
sum of the stages by about 0.1 ms. The budget is 200 ms, which leaves 11 to 27 times
margin in the warm figures and 7 to 17 times in the cold ones.

### 6.7 Startup: compile from source versus load the blob

Commands: the four `startup-*` lines in section 6.1. Each `startup-compile` run is a
single cold call in its own process. Its timer covers the compile, runtime
construction, instance creation and one flush, and it excludes reading the file. Each
`startup-load` timer covers deserializing and verifying the blob, runtime construction,
instance creation and one flush. It also excludes reading the file, so both paths
start from bytes already in memory.

Raw, set B round 1:

```
bench=startup path=parse-check-compile-first-frame ns=341486 bytes=1100
bench=startup path=parse-check-compile-first-frame ns=51096753 bytes=151559
bench=startup path=load-verify-first-frame ns=51116 bytes=1555
bench=startup path=load-verify-first-frame ns=1045407 bytes=201379
```

| Path | Input | Set B median (min to max) | Set A median (min to max) |
|------|-------|---------------------------|---------------------------|
| Compile from source to first frame | Switch, 1,100 B | 0.316 ms (0.199 to 0.347) | 0.157 ms (0.147 to 0.221) |
| Compile from source to first frame | 5,008 lines, 151,559 B | 28.114 ms (15.341 to 51.097) | 12.435 ms (10.569 to 19.954) |
| Load and verify blob | Switch, 1,555 B | 0.048 ms (0.031 to 0.051) | 0.031 ms (0.025 to 0.038) |
| Load and verify blob | 5,008 lines, 201,379 B | 1.030 ms (0.598 to 1.097) | 0.496 ms (0.443 to 0.597) |

Loading the blob is 27x faster for the large file in set B (28.1 ms against 1.03 ms)
and 6.6x faster for the Switch. The blob is 1.33 times the source size. This is
not process startup: no executable was started and no window was created.

### 6.8 Summary against the budgets

| Budget (proposal) | Target | Measured, set B | Measured, set A | Verdict |
|-------------------|--------|-----------------|-----------------|---------|
| Bindings per frame (§9.2) | below 0.1 ms for "unos miles" | 38.2 us for 1,000 changed | 23.9 us for 1,000 | met for 1,000; edge at about 2,600 changed (B) or 4,200 (A) |
| Memory per node (§9.3, §22) | 96 B | 71.0 B live; 116 B capacity; 160 B RSS | 71.0 live; 116 capacity; 160 RSS | met for live bytes only |
| Edit to visible, desktop (§20, §22) | 200 ms | 18.2 ms warm; 26.8 ms cold | 7.3 ms warm; 11.7 ms cold | met, measured to first frame only |
| Cold start "hola mundo" (§22) | 120 ms | not measured | not measured | see section 9 |

## 7. Fuzzing

Target: `spikes/s3-lang/fuzz/fuzz-parser.cc`. If the first byte is `0x01`, the input is
passed to the blob loader. Otherwise it goes to `compileSource`, and if that succeeds
the program is instantiated and flushed. Seeds are the five files in
`spikes/s3-lang/fuzz/corpus` (`repeater`, `small`, `state`, `switch`, `when`) and a
28-entry dictionary, `spikes/s3-lang/fuzz/nac.dict`.

Build: clang 23.1.5, Release, `S3_FUZZ=ON`, with `-fsanitize=fuzzer,address,undefined`
and `-fno-omit-frame-pointer` (from `CMakeLists.txt`, lines 27 to 37). The
configuration was taken from `build/scratch-s3/b-fuzz/CMakeCache.txt`: Release,
`/usr/bin/clang++`, Ninja, the Conan toolchain and `S3_FUZZ=ON`. The configure line
itself was not saved.

Command, the 600-second run (flags as they appear in the log headers; the wrapper line
was not saved):

```sh
build/scratch-s3/b-fuzz/s3-fuzz-parser build/scratch-s3/fuzz-long/corpus spikes/s3-lang/fuzz/corpus -dict=spikes/s3-lang/fuzz/nac.dict -max_total_time=600
```

The rerun in this section uses the same command with a fresh corpus directory and
`-max_total_time=60`.

| Run | Binary | Duration | Runs | Outcome |
|-----|--------|----------|------|---------|
| Smoke, `fuzz-smoke.log` | before `5ea3bdb` | 61 s | 730,814 | exit clean, peak RSS 457 MB |
| Long run 1, `fuzz-long.log` | before `5ea3bdb` | stopped by the sanitizer | not recorded | ASan stack overflow in `Checker::checkExpr` |
| Replay of the crash input | after `5ea3bdb` | 33 ms | 1 input | exit 0 |
| Long run 2, `fuzz-long2.log` | after `5ea3bdb` | 601 s | 4,253,704 | exit 0, 9,590 new units, peak RSS 503 MB |
| Rerun, `fuzz-doc-60s.log` | after `5ea3bdb` | 61 s | 385,788 | exit 0 |

Crash found by long run 1: `Checker::checkExpr` (`checker.cc:599`) recursed through
`checkUnary` (`checker.cc:681`) on a chain of about 2,000 unary and binary operators.
The crash input is 2,162 bytes. The parser bounded parentheses, ternaries and members,
but not operator chains, so the checker received an unbounded tree.

Fix in `5ea3bdb`: each `Expr` records its depth (`checkedTree`, `parser.cc:51`), and
`DepthGuard` runs in `parseUnary`. A tree deeper than 96 is rejected as `tooDeep`.
Three tests were added: 5,000 `!` operators are rejected, a 1,000-term `+` chain is
rejected, and a 61-term chain is accepted. The first attempt at the fix aborted with
SIGABRT, because the binary loop stored an error into `left` and carried on. The
fix returns the error at once.

Not measured: coverage, and the number of distinct inputs the corpus reached.
The crash input is kept at
`build/scratch-s3/fuzz-long/crash-8f98661b8a891b0719764862b2bea08581ef5218`, which is
gitignored.

## 8. AI benchmark design (not run)

No model API was called in this spike. This section is a design for the §21 KPI
(at least 80 % of tasks compile on the first try, in S3). Its runner is not written.

Tasks: 30, in six categories, none of them used as examples in the prompt.

| Category | Tasks | Covers |
|----------|-------|--------|
| Static layout and literals | 6 | items with literal sizes, theme tokens, `dp` and `ms` units |
| Bindings and expressions | 6 | ternaries, comparisons, length arithmetic, the literal `0` rule |
| Components and properties | 5 | `in`, `out`, `inout` and `private` properties with defaults, nested children, `id` |
| Two-way bindings and callbacks | 5 | `<=>`, `callback` and `onSignal: root.callback(args)` |
| States and `when` | 4 | `when` desugared to a ternary, `state` declarations |
| Repeaters | 4 | `model X: Row by key`, `for row in model`, root level only |

Prompt for each attempt: the EBNF from section 5, a short list of catalog names
(items, nodes, records, theme tokens), the Switch example, and the task text. The
model gets no compiler feedback on its first answer and returns one `.nac` file.

Scoring:

- Primary, the §21 KPI: compile on the first answer. A task counts as passing if
  `s3-nac` exits 0 on that answer. Target at least 80 %, which is 24 of 30.
- Secondary, behavior: each task has a check script. It loads the compiled program,
  sets inputs, flushes, reads slots and compares them with expected values. A task
  passes only if it compiles and every check passes.
- Repetitions: 3 samples per task and model, default sampling. At least two model
  families, so that a result is not an artifact of one model.
- Analysis: a histogram of `ErrorCode` values across failures, and pass rates per
  category. The histogram shows which rules models miss. Fixes go to the diagnostics
  and the grammar notes, and then the benchmark is rerun, so that the prompt is not
  tuned on the tasks it measures.

Cost: not estimated, because no pricing was checked in this spike.

## 9. Not measured

- Frame costs above 1,000 changed bindings. The break-even count (section 6.5) is an
  extrapolation.
- Rendering, vsync, damage regions, idle wakeups and power. RAPL was not read. A
  headless run cannot show these, so they need a follow-up on a desktop with a window.
- Platforms: Linux x86-64 only. No claim is made for Windows, macOS, iOS or Android.
  No ARM device was used, so the §22 Android and iPhone budgets are untested.
- Process startup and the 120 ms "hola mundo" budget (§22). Only compile and blob
  load within one process were timed.
- Register VM: only the literature figures in section 11.16, not an implementation.
- Layout: Yoga is not in this spike. `knob.x` in the example matches the expected
  value because the example sets it literally.
- Animation runtime: `animate` parses and checks, with no effect at run time.
- `tr()`, previews, `test` blocks, CST and language-server features.
- Incremental compilation: only full recompiles were measured.
- Generated C++ headers (proposal §9, `.nac.hxx`).
- Blob cycle checking. The loader validates indices and stack depth, but it does not
  reject a cyclic binding graph in a blob. The fuzzer feeds random bytes to the loader,
  but no test targets cycles, and the effect of a cycle was not tested.
- Quiet-machine numbers. Every run shared the machine with other load.
- The AI benchmark (section 8): designed, not run.

## 10. Recommendation

Adopt one execution path, bytecode in dev and in release, as ADR 0008 (Proposed).
The measured costs meet the §22 budgets on this desktop, and the costs that were
measured do not justify a second path that generates C++.

Conditions before acceptance:

1. Measure the frame target on target hardware, with at least 2,000 changed bindings
   on a phone-class CPU. The desktop break-even is 2,600 to 4,200, so the margin on
   weaker hardware is the open risk.
2. Repeat the frame, dev-loop and memory numbers on a quiet machine.
3. Run the AI benchmark (section 8) before accepting the syntax of ADR 0008.
4. Define the memory budget as live bytes, and state how capacity is handled. Reserving
   exact capacity at build time would bring capacity close to the live figure.
5. Keep the 96-level depth bound and the fuzz target in CI, as in §19.1 (the 60-second
   per-PR lane).

## 11. Judgment calls

1. Instruction size. `Instruction` is 8 bytes: a `uint8` opcode, padding and a
   `uint32` operand (`sizeof` is 8 on this ABI). Commit `814cb8c` says "32-bit-word
   stack VM". That is wrong. The commit was not amended, following the no-amend rule.
   This report is the correction.
2. The literal `0` is dimensionless and is accepted for length and duration. Other
   unitless numbers are rejected. The §8 example uses `inset: 0`, while the proposal
   says "unidades obligatorias" (§8, line 662). The literal `0` is the only exception.
3. `s` is normalized to `ms` in the checker, so `1s` and `1000ms` are the same value.
4. `when` desugars to a ternary against the catalog default. It is not a state machine.
5. Two-way bindings are slot aliasing, not runtime links.
6. Repeaters are root-only and cannot nest (checker error `nestedRepeater`).
7. The keyed diff requires unique keys within one update. The runtime does not check
   this. It is a documented precondition.
8. The depth bound of 96 covers members, parentheses, ternaries, unary and binary
   chains. It was added after fuzzing, not planned up front.
9. ADR number. The brief assigns 0008 to this decision. Appendix C of the proposal
   (lines 1581 to 1595) assigns 0008 to "Sintaxis y tipos de `.nac`" and 0010 to
   "Un solo camino de ejecución (resultado de S3)". The draft keeps 0008 as assigned.
   The numbering must be reconciled before acceptance.
10. Dev-loop budget. Warm and cold figures are both reported. The budget is compared
    with the warm median, and the cold median is shown alongside it.
11. Memory measured as live bytes. Capacity and RSS are reported next to it, not
    folded into the budget.
12. Startup timers include one flush, so they measure "first frame" and not the
    first paint.
13. Load. Sets A and B ran on a shared machine, and replicate C has no load log. The
    medians and ranges are reported as they are.
14. The row memory figure (93 B per node) counts the synthetic root Item as a node,
    the same convention as the Switch's four nodes. Under the other convention the row
    would be 186 B per node, above budget. The convention matters.
15. Reserved words. Binding, two-way and child names skip the parser's reserved-word
    check. The checker rejects them, but with `unknownProperty` and not `reservedWord`.
    Not changed in the spike.
16. Register versus stack VM. Shi, Casey, Ertl and Gregg, "Virtual Machine Showdown:
    Stack Versus Registers", VEE 2005, and ACM TACO 4(4), 2008, DOI
    10.1145/1328195.1328197. The figures that matter here (a register machine executes
    about 46 % fewer VM instructions and has about 26 % larger bytecode, and it runs
    about 1.48 times faster on AMD64 with switch dispatch) come from search excerpts.
    The full text could not be read: ACM returned 403, the TCD host failed DNS, and
    the slides came back as a binary PDF. The stack VM was chosen for compact encoding
    and simplicity. The register alternative was not implemented or measured.

## 12. Reproduce from a clean folder

Verified on 2026-12-15 at `5ea3bdb`, in a fresh clone under
`build/scratch-s3/clean-check` (script: `build/scratch-s3/clean-check.sh`, log:
`build/scratch-s3/clean-check.log`). Every command ran under `nacar-capped`, with
`DISPLAY` and `WAYLAND_DISPLAY` unset.

```sh
git clone --branch spike-s3-lang <repository> clean
cd clean
conan install spikes/s3-lang --output-folder=build/conan -s build_type=Release --build=missing
cmake -S spikes/s3-lang -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$PWD/build/conan/conan_toolchain.cmake"
cmake --build build/cmake -j 2
./build/cmake/s3-tests
./build/cmake/s3-nac spikes/s3-lang/examples/switch.nac
```

Result in that run:

- The build finished with zero warnings (`grep -c warning` on the log printed 0).
- `s3-tests`: `All tests passed (151 assertions in 45 test cases)`, `TESTS_EXIT=0`.
- `s3-nac` on the switch example printed `root.width=52`, `track.color=4.29062e+09`,
  `knob.x (unchecked)=2`, `track.color (checked)=4.28019e+09`,
  `root.opacity (disabled)=0.38`, `callbacks=1 evaluations=18`, and `NAC_EXIT=0`.

Fuzz target, same clean tree with clang. This configuration uses the flags recorded
for `build/scratch-s3/b-fuzz`, but it was not run from a clean clone:

```sh
cmake -S spikes/s3-lang -B build/fuzz -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=/usr/bin/clang++ -DCMAKE_TOOLCHAIN_FILE="$PWD/build/conan/conan_toolchain.cmake" -DS3_FUZZ=ON
cmake --build build/fuzz -j 2
mkdir -p build/corpus-out
build/fuzz/s3-fuzz-parser build/corpus-out spikes/s3-lang/fuzz/corpus -dict=spikes/s3-lang/fuzz/nac.dict -max_total_time=60
```

Benchmarks: the commands in section 6.1, run with the Release tree.

## 13. Commits

| Commit | Subject |
|--------|---------|
| `25a8a6d` | feat(spike-s3): parse the .nac subset with Result errors |
| `5861b61` | feat(spike-s3): type-check the subset and lay out slots per template |
| `814cb8c` | feat(spike-s3): compile to a stack bytecode with dirty propagation (message states "32-bit-word"; see section 11.1) |
| `c9d3ad7` | feat(spike-s3): precompiled bytecode format that verifies before running |
| `f7224ad` | feat(spike-s3): benchmark the VM against hand-written C++ and fuzz the parser |
| `5ea3bdb` | fix(spike-s3): bound expression tree depth found by fuzzing |

## 14. Sources

- Proposal `propuesta-nacar-v2-cpp.md` (in the Argus research notes, read only):
  §2.1 table row "Bindings"; §8 (`.nac` example, "unidades obligatorias"); §9.2 (single
  execution path, "<0.1 ms"); §9.3 (96 B per node); §19.1 (fuzzing lane); §20 (edit
  to visible, 200 ms); §21 (80 % KPI); §22 (budgets); §26 (F0 row for S3); Appendix C
  (ADR numbering).
- Shi, Casey, Ertl, Gregg, "Virtual Machine Showdown: Stack Versus Registers", VEE
  2005; ACM Transactions on Architecture and Code Optimization 4(4), 2008,
  DOI 10.1145/1328195.1328197. Figures from search excerpts only; the full text was
  not read (section 11.16).
- Format of the decision records follows `docs/decisions/0006-environment-reads.md`.
