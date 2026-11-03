# 2026-11-02 — class-body statements at their source position (+3 PASS, 1 exposure)

Iteration 525. Frontier: the class/module-body statement rung (164 sole-obstacle
programs), which iteration 470 prototyped as a DETACH pass and reverted (5 PASS /
1 BUILDFAIL / 3 DIFF over a 9-program delta, the DIFFs being include/method-version
programs).

## What was built

Pass 1 records a top-level class/module body's non-declaration statements instead
of refusing them (`cb_cls`/`cb_node`, capped at 64 per program — more keeps the
refusal). Pass 2 walks the top-level statements in source ORDER and, at the class
statement's own position, reopens the type (`class <emitted>` … `end`) and emits
the recorded statements inside it.

Probed first: `puts "before"; class Foo; puts "in body"; def x = 1; end; puts
"after"` — the emitted program declined them (refusal) and, with the naive
"emit inside the hoisted class body" variant, printed `in body` BEFORE `before`
(the whole point of the detach). With the two-phase form it prints
`before / in body / after`, exactly CRuby, and Crystal accepts the reopening.

Gating (each MEASURED against iteration 470's degradations): a class whose body
mentions `include`/`prepend`/`extend`, or that declares the same method name twice
(a method VERSION), keeps the refusal — the analyzer resolves both ahead of
emission. Nested classes keep it too (their statements are not in the top-level
stream).

## Result

Manifest delta is 5 programs, all REFUSED at the baseline: **3 REFUSED→PASS**
(`test_body_local_invented_name_spelling`, `test_eval_with_method_block`,
`test_global_read_by_class_body_call`) and 1 REFUSED→BUILDFAIL exposure
(`test_const_hash_seed_widened_by_store`, which emits a `struct a` body statement
Crystal rejects — the next seam), while `test_method_version_poly_class` (iteration
470's DIFF) stays REFUSED thanks to the version gate.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
those 5 rows, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,471**, DIFF **86**, BUILDFAIL **318**, REFUSED **7,282**.
