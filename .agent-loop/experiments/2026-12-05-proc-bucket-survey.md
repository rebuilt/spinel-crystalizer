# 2026-12-05 — the `proc { }` bucket, measured (frontier survey for the next item)

**Question.** After the blockless-`map` rung landed, which single fix clears the most
programs? The BUILDFAIL list is 121 singletons, so the frontier is in the REFUSED set.

**Command.** Re-emitted all 9,159 corpus programs with the current binary
(`bin/spinel --target crystal <prog> -S`, `SPINEL_CRYSTAL_WHYS=1`, 24 jobs, logs in
`/tmp/opencode/n288/whys/`) and aggregated each program's obstacle SET with one awk
pass — a program counts towards a bucket only when that reason is its ONLY distinct
obstacle, i.e. a fix clears it outright. (`scripts/crystal_obstacle_survey.sh` does
the same job but collapses every quoted name to `'X'`, which is why its
`method 'X' is not in the Crystal subset` line reads 455 while the per-name sum
below reads 309: the collapsed bucket also counts programs with two or more
DIFFERENT unknown method names.)

**Hypothesis.** One translatable method name dominates the bucket.

**Result — programs whose sole obstacle is `method '<name>' is not in the Crystal
subset`, by name (309 total):**

```
 36 proc        27 Complex     24 class      19 method     18 ffi_func
 10 define_method  9 b          5 hash        4 eval        4 encoding
  4 class_eval   3 system       3 pack        3 lazy        3 insert
  3 equal?       3 caller       3 bsearch     3 alias_method 2 each of
  valid_encoding? to_r String shout sample remove_instance_variable private
  pp merge! members lambda instance_variables include gsub! force_encoding find
```

**Conclusion.** `proc` (36) is the largest single-name bucket and the only one whose
model already exists: the backend emits the `->(..) { }` and `lambda { }` literals
(n30), a lenient arity at the `.call` site and `arity`/`lambda?`/`parameters`
(n206–n208), `Symbol#to_proc` as a value and `Proc#to_proc` — Kernel#proc is the
last literal of the family. `Complex` (27) and `method` (19) are the parked value
models, `ffi_func` (18) is out of scope, `define_method` (10) needs an analyzer
scope (measured dead end), and the `class` (24) rows are the parked class-value
dispatch, so none of them is a name translation. So the next item is `proc { }`.

**Cross-checks the same run.** `crystal_obstacle_survey.sh`: 6,315 refused, 2,317
with one sole obstacle; the buckets above `proc` are all parked rungs (the
exception-class catch mapping 218, a poly/unknown ivar 187, lambda/proc 83, pattern
matching 81, 64-bit overflow 67, immutable-String `<<` 56).
`crystal_buildfail_survey.sh .agent-loop/corpus/20261205-124328`: 121 BUILDFAILs,
121 singletons, no cluster of 2; the visible families (wrong-arity guards, a
class-VALUE receiver, the boxed `SpValue` dispatch) are the parked rungs again.
