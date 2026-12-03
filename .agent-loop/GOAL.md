# Goal: a working Ruby-to-Crystal cross-compiler

Spinel's Crystal backend reuses the parser and the whole-program analyzer and
emits Crystal instead of C. The point is a cross-compiler that turns supported
Ruby into Crystal whose observable behaviour matches CRuby.

## The non-negotiable gate

Every commit must satisfy all of these. The driver checks them independently;
the agent must not trust its own transcript over the scripts.

```sh
bash scripts/crystal_agent_gate.sh        # build + refusal + manifest + inventory + ledger
```

and, after a full corpus run:

```sh
bash scripts/crystal_corpus_gate.sh <run>/results.txt   # zero baseline-PASS regressions
bash scripts/crystal_diff_inventory.sh <run>/results.txt
```

A change may add PASSes, and may convert a DIFF or BUILDFAIL into an honest,
named refusal. It may never turn a baselined PASS into anything else.

## Milestones

Current baseline at the start of the loop (2026-10-24, committed tree):

```
PASS 850   DIFF 98 (30 fixable, 52 structural, 16 environmental)
BUILDFAIL 396   EXITDIFF 2   REFUSED 6593   (7,939 programs)
```

After the fifth upstream sync (2026-10-31, `upstream/master` `00abb4825`), the
corpus is **9,159** programs and the baseline is **PASS 1,314 / DIFF 105
(14 fixable, 70 structural, 21 environmental) / EXITDIFF 2 / BUILDFAIL 363 /
REFUSED 7,375** from run `20261031-174500` (0 regressions against the pre-merge
baseline).

Working order: **M2 → M1 → M3 → M4**. M1 is a running measurement and, with M2
closed, M3 work is what moves it; do not hold M3 back waiting for M1.

- [x] **M1 — 1,000 PASS, zero regressions.** — **closed 2026-10-28
      (iteration 174)**: loop-owned full run `20261028-083539` reports
      **1,012 PASS, 0 regressions** and the re-baselined
      `test/crystal_corpus_baseline.txt` passes the corpus gate. 43 programs
      gained over the 969 adoption, 0 lost. Iteration 182 adopted the next full
      run `20261028-102250`: **1,015 PASS, 0 regressions**, and iteration 186 the
      next one `20261028-121459`: **1,020 PASS, 0 regressions**, and iteration 190
      `20261028-144336`: **1,034 PASS, 0 regressions**, and iteration 194
      `20261028-154659`: **1,039 PASS, 0 regressions**, and iteration 198
      `20261028-163146`: **1,042 PASS, 0 regressions**, and iteration 206
      `20261028-174235`: **1,047 PASS, 0 regressions** (DIFF 71, EXITDIFF 2,
      BUILDFAIL 322, REFUSED 6,497), 5 gained, 0 lost, and iteration 199 a further
      **+4 PASS** (1,046 expected) from the Time rung, and iteration 200 a further
      **+1 PASS** (1,047 expected) from its unit form, and iteration 204 a further
      **+5 PASS** (1,052 expected) from user globals, and iteration 205 a further
      **+1 PASS** (1,053 expected) from parenthesising a global `op=`. The count
      continues below.
      Requires a loop-owned full corpus run and a deliberate re-baseline of
      `test/crystal_corpus_baseline.txt`. Record the new count here.
      Progress: **1,121 PASS** re-baselined from run `20261029-125834`
      (iteration 258; 0 regressions, 68 DIFFs classified, inventory clean). The
      previous re-baselines were 1,119 from `20261029-120806` (iteration 253),
      1,114 from `20261029-104723` (iteration 248),
      1,114 from `20261029-094407` (iteration 243), 1,113 from
      `20261029-083528` (iteration 238) and 1,099 from `20261029-064815`
      (iteration 232, commit `ce5447dfa`).
      The 1,113 run covered iterations 233–237 (+14: strftime +1, nil-argument
      parameter widening +9, fixed Time renderings +2, masgn over a union of
      array types +1, user classes under the case-op dispatch +1), and
      iterations 238–242 add one PASS (the object-array gap store) plus four
      named refusals, and iterations 244–247 twelve more refusals, so the 1,114
      run (BUILDFAIL 323) is at HEAD; iteration 249 adds one PASS (poly global
      truthiness +1), and iteration 251 two more (`Hash#slice`/`#except`), so the
      run is at HEAD; iteration 255 adds one more (Array#fill range, +1), so the
      run is at HEAD; iteration 259 adds one more (Hash#count entries),
      iteration 261 one more (`Dir.glob` negated classes), iteration 262 one
      more (Float runtime-ndigits rounding) and iteration 263 two more (the
      zero-argument Array set operations and the empty `[].sample`), and
      iteration 264 four more (the global slot type consistency and the boxed
      `equal?` operand) and iteration 265 four more (the pinned global
      containers, the three string-global mutation programs and the boxed
      `.class` shim), iteration 266 one more (the bare `Hash.new` in a typed
      global slot), iteration 267 one more (the `uniq` block row), iteration 268
      one more (the each_cons short window), iteration 269 four more (the
      self-returning Range/Hash iterators), iteration 270 one more (the
      nested poly index read), iteration 271 one more (the boxed array
      shovel) and iteration 272 one more (the min/max comparator block).
      Iteration 273 adopted run `20261029-185031` at HEAD: **1,144 PASS,
      0 regressions** (DIFF 57, EXITDIFF 2, BUILDFAIL 313, REFUSED 6,423);
      `test/crystal_corpus_baseline.txt` is re-baselined from it. Iteration 274
      adds three more (a local assignment in value position: +3 PASS, +3
      BUILDFAIL, no new DIFF), and iteration 275 one more (`Integer#chr`'s
      binary byte plus definite-String call receivers for chomp/ord/chop:
      +1 PASS, +2 BUILDFAIL, no new DIFF), and iteration 276 one more
      (`Array#insert` on a literal receiver: +1 PASS, no new DIFF), and
      iteration 277 two more (`Array#fetch_values` plus the boxed empty-literal
      `prepend`: +2 PASS, no new DIFF). Iteration 278 adopted run
      `20261030-081452` at HEAD: **1,151 PASS, 0 regressions** (DIFF 57,
      EXITDIFF 2, BUILDFAIL 318, REFUSED 6,411); the baseline is re-baselined
      from it. Iteration 279 adds one more (`Integer#divmod`'s Array shape:
      +1 PASS, no new DIFF), and iteration 280 three more (`Hash#values_at`
      Array/nil shape and `Hash#fetch_values`: +3 PASS, no new DIFF), and
      iteration 281 three more (`instance_of?`'s exact-class arm plus the
      `is_a?(Kernel)` fold: +3 PASS, one REFUSED→BUILDFAIL, no new DIFF), and
      iteration 282 two more (Float modulo's signed zero plus `modulo`/`div`/
      integer `/=`: +2 PASS, no new DIFF), and iteration 283 three more
      (`.class.to_s`/`.name` rendering through the class shim, including the
      DivisionByZeroError name: +3 PASS, one REFUSED→DIFF that swaps an
      inventory row), and iteration 284 one more (the three-argument Array
      slice store: +1 PASS and one BUILDFAIL→REFUSED), and iteration 285 one
      more (nested-class name rendering: +1 PASS, retiring a 283 DIFF).
      Iteration 286 adopted run `20261030-124333` at HEAD: **1,164 PASS,
      0 regressions** (DIFF 57, EXITDIFF 2, BUILDFAIL 317, REFUSED 6,399);
      `test/crystal_corpus_baseline.txt` is re-baselined from it. Iteration 288
      adds two more (two nil-boundary bugs: +2 PASS and one BUILDFAIL→DIFF), and
      iteration 289 one more (`&&`/`||` right operands take the nil-tolerant
      `[]?` read: +1 PASS). Iteration 290 adopted run `20261030-140648` at HEAD:
      **1,168 PASS, 0 regressions** (DIFF 56, EXITDIFF 2, BUILDFAIL 314,
      REFUSED 6,399); `test/crystal_corpus_baseline.txt` is re-baselined from
      it. Iteration 291 adds one more (masgn union targets plus the
      `sp_len_any`/truthiness-read fixes: +1 PASS) and iteration 292 twenty-one
      more (a user class named `Box` is emitted under `Sp_Box` instead of being
      refused: +21 PASS, +14 BUILDFAIL, +2 DIFF) and iteration 293 two more (the
      dispatch seam's SpStr arms: +2 PASS, the 292 DIFFs closed), and iteration
      294 three more (`Array#rotate!`/`#reverse!`: +3 PASS, one
      REFUSED→BUILDFAIL). Iteration 295 adopted run `20261030-151729` at HEAD:
      **1,195 PASS, 0 regressions** (DIFF 56, EXITDIFF 2, BUILDFAIL 328,
      REFUSED 6,358); `test/crystal_corpus_baseline.txt` is re-baselined from
      it. Iteration 296 adds one more (top-level `include Math`: +1 PASS) and
      iteration 297 one more (Array range/slice nil reads: +1 PASS, one
      REFUSED→DIFF, one REFUSED→BUILDFAIL). Iteration 300 adopted run
      `20261030-160515` at HEAD: **1,197 PASS, 0 regressions** (DIFF 57,
      EXITDIFF 2, BUILDFAIL 329, REFUSED 6,354); the baseline is re-baselined
      from it. Iteration 301 adds one more (`test_format_binary`: Ruby's
      %b/%B binary conversion, DIFF→PASS) and iteration 302 two more
      (array-literal splats: +2 PASS, +4 REFUSED→BUILDFAIL), so the next
      adoption. Iteration 305 adopted run `20261030-164439` at HEAD: **1,200
      PASS, 0 regressions** (DIFF 56, EXITDIFF 2, BUILDFAIL 333, REFUSED 6,348);
      the baseline is re-baselined from it. Iteration 306 adds four more (an ivar
      assignment in value position: +4 PASS, +14 REFUSED→BUILDFAIL, one
      REFUSED→DIFF), and iteration 308 two more (translated names pass the
      allowlist gate: +2 PASS) and iteration 309 two more (index compound
      assignment: +2 PASS, +3 REFUSED→BUILDFAIL, one REFUSED→DIFF). Iteration
      310 adopted run `20261030-174855` at HEAD: **1,208 PASS, 0 regressions**
      (DIFF 58, EXITDIFF 2, BUILDFAIL 348, REFUSED 6,323); the baseline is
      re-baselined from it. Iteration 311 is a correctness fix (a splat
      argument is not an omitted one: one BUILDFAIL→REFUSED) and iteration 313
      one more (a multi-assign to instance variables: +1 PASS). Iteration 315
      adopted run `20261030-185147` at HEAD: **1,209 PASS, 0 regressions**
      (DIFF 58, EXITDIFF 2, BUILDFAIL 347, REFUSED 6,323); the baseline is
      re-baselined from it. Iteration 316 adds four more (a qualified class in
      `is_a?`: +4 PASS) and iteration 317 five more (`Regexp.new`/`compile`:
      +5 PASS, +3 REFUSED→BUILDFAIL, +6 REFUSED→DIFF in the regexp dialect),
      and iteration 320 adopted run `20261030-194323` at HEAD: **1,218 PASS,
      0 regressions** (DIFF 64, EXITDIFF 2, BUILDFAIL 350, REFUSED 6,305); the
      baseline is re-baselined from it and the six new regexp-dialect DIFFs are
      inventoried (family `regexp`). Iteration 321 adds three more
      (`String#match`/`Regexp#match` with a block: 3 BUILDFAIL→PASS, no new
      DIFF), so the next adoption should read **1,221**. Iteration 322 adds one
      more (a user class's own `nil?` via `sp_nil_pred_user` + the `sp_nil_pred`
      overload set and a split guard: 1 BUILDFAIL→PASS, no new DIFF), so the
      next adoption should read **1,222**. Iteration 323 adds one more (the
      emitted class header/body for an inheritance chain: the parent is spelled
      through `cr_class_type_name` and an inherited attr reader is no longer
      copied into the subclass; 1 BUILDFAIL→PASS, no new DIFF), so the next
      adoption should read **1,223**. Iteration 324 adds two more (a
      hand-written getter over a nilable ivar asserts like a generated reader,
      and its ivar's empty-literal pin is found through the chain: 2
      BUILDFAIL→PASS, no new DIFF), so the next adoption should read **1,225**.
      Iteration 325 adopted run `20261030-211416` at HEAD: **1,225 PASS,
      0 regressions** (DIFF 64, EXITDIFF 2, BUILDFAIL 343, REFUSED 6,305); its
      7 transitions are exactly iterations 321–324 (all BUILDFAIL→PASS) and the
      baseline is re-baselined from it. Iteration 326 adds one more
      (`Array#eql?` on a monomorphized poly parameter plus uniq's eql? dedupe:
      1 BUILDFAIL→PASS and one BUILDFAIL→DIFF whose inventory row is owed), so
      the next adoption should read **1,226**. Iteration 327 adds one more
      (Crystal's combinatorics index with Int32 internally, so an integer count
      is narrowed: 1 BUILDFAIL→PASS and one BUILDFAIL→DIFF owed), so the next
      adoption should read **1,227**. Iteration 330 adopted run
      `20261030-222506` at HEAD: **1,227 PASS, 0 regressions** (DIFF 66,
      EXITDIFF 2, BUILDFAIL 337, REFUSED 6,307); its 6 transitions are exactly
      iterations 326–329 (2 PASS, 2 DIFF, 2 REFUSED) and the baseline is
      re-baselined from it with both owed inventory rows. Iteration 331 adds one
      more (`Klass === x` narrows like `x.is_a?(Klass)`: 1 BUILDFAIL→PASS, no
      new DIFF), so the next adoption should read **1,228**. Iteration 332 adds
      nine more (a literal nil in `initialize` makes the ivar nilable, plus the
      nil-tolerant class/identity test reads: 9 BUILDFAIL→PASS, no new DIFF), so
      the next adoption should read **1,236**. Iteration 333 adds two more (a
      global written a mutable SpStr gets a `String | SpStr` slot: 2
      BUILDFAIL→PASS, no new DIFF), so the next adoption should read **1,238**.
      Iteration 334 adds one more (Ruby's multi-argument `concat` folds into a
      chain of one-argument calls: 1 BUILDFAIL→PASS, no new DIFF), so the next
      adoption should read **1,239**. Iteration 335 fixes the aliasing
      divergence that rung introduced (a multi-argument `concat` snapshots its
      arguments through `sp_concat_n`: 1 DIFF→PASS), so the next adoption should
      read **1,241**. Iteration 336 adds one more (a literal `concat` receiver
      is widened with `of T?` when the argument may hold nil: 1 BUILDFAIL→PASS,
      no new DIFF), so the next adoption should read **1,242**. Iteration 340
      adopted run `20261031-005151` at HEAD: **1,242 PASS, 0 regressions**
      (DIFF 66, EXITDIFF 2, BUILDFAIL 325, REFUSED 6,304); its transitions are
      exactly iterations 331–339 (15 PASS gains, 2 REFUSED→BUILDFAIL, 1
      BUILDFAIL→REFUSED) and the baseline is re-baselined from it. Iteration
      341 adds one more (a setter on a poly receiver dispatches per class with
      a NoMethodError else arm: 1 BUILDFAIL→PASS, no new DIFF), so the next
      adoption should read **1,243**. Iteration 347 adopted run
      `20261031-013619` at HEAD: **1,243 PASS, 0 regressions** (DIFF 66,
      EXITDIFF 2, BUILDFAIL 322, REFUSED 6,306); its transitions are exactly
      iterations 341–344 and the baseline is re-baselined from it. Iteration 351
      adopted run `20261031-022811` at HEAD: **1,243 PASS, 0 regressions**
      (DIFF 66, EXITDIFF 2, BUILDFAIL 316, REFUSED 6,312); its only transitions
      are iteration 346's six class-value refusals. Iteration 360 adopted run
      `20261031-035023` at HEAD: **1,244 PASS, 0 regressions** (DIFF 66,
      EXITDIFF 2, BUILDFAIL 313, REFUSED 6,314); its three transitions are
      iterations 356–357 (one BUILDFAIL→PASS, two BUILDFAIL→REFUSED) and the
      baseline is re-baselined from it. Iteration 361 adds four more (a foreign
      store widens a non-empty array literal: 4 BUILDFAIL→PASS, no new DIFF), so
      the next adoption should read **1,248**. Iteration 362 adds one more (a
      single-index store widens the same carrier: 1 BUILDFAIL→PASS), so the next
      adoption should read **1,249**. Iteration 363 adds one more (the boxed
      multi-argument `concat` and the `Array(UInt8)` source overload: 1
      BUILDFAIL→PASS, no new DIFF), so the next adoption should read **1,250**.
      Iteration 364 adds one more (a fresh mixed-literal tuple read is narrowed:
      1 BUILDFAIL→PASS, no new DIFF), so the next adoption should read
      **1,251**. Iteration 365 adopts run `20261031-052522` at HEAD: **1,251
      PASS, 0 regressions** (DIFF 66, EXITDIFF 2, BUILDFAIL 306, REFUSED 6,314);
      its seven transitions are exactly iterations 361–364 and the baseline is
      re-baselined from it. Iteration 366 adds one more (a constant hash filled
      inside a block pins K/V from its first store: 1 BUILDFAIL→PASS, no new
      DIFF), so the next adoption should read **1,252**. Iteration 367 converts
      two build errors into named refusals (a String-mutating parameter called
      with an object: 2 BUILDFAIL→REFUSED), so the run should read **1,252
      PASS, BUILDFAIL 303, REFUSED 6,316**. Iteration 368 converts two more
      build errors into named refusals (a call on a polymorphic parameter), so
      the run should read **1,252 PASS, BUILDFAIL 301, REFUSED 6,318**. Iteration
      369 adds one PASS (a `map!` block answering a foreign kind widens the
      receiver: 1 BUILDFAIL→PASS), so the run should read **1,253 PASS,
      BUILDFAIL 300**. Iteration 370 adopts run `20261031-063957` at HEAD:
      **1,253 PASS, 0 regressions** (DIFF 66, EXITDIFF 2, BUILDFAIL 300,
      REFUSED 6,318); its six transitions are exactly iterations 366–369 and the
      baseline is re-baselined from it. Iteration 371 adds three more (a mixed
      array literal's constant-index read is narrowed: 3 BUILDFAIL→PASS, no new
      DIFF), so the next adoption should read **1,256**. Iteration 372 converts
      one more build error into a named refusal (Struct#values_at: 1
      BUILDFAIL→REFUSED), so the run should read **1,256 PASS, BUILDFAIL 296,
      REFUSED 6,319**. Iteration 373 adds three PASSes (Hash pair methods
      materialize their pairs: 1 BUILDFAIL→PASS and two REFUSED→PASS), so the
      run should read **1,259 PASS, BUILDFAIL 295, REFUSED 6,317**. Iteration
      374 adds one PASS (`member?` is the include?/key? alias) and one named
      refusal, so the run should read **1,260 PASS, BUILDFAIL 293, REFUSED
      6,318**. Iteration 375 converts one more build error into a named refusal
      (String-range `member?`), so the run should read **1,260 PASS, BUILDFAIL
      292, REFUSED 6,319**. Iteration 376 adopts run `20261031-075347` at HEAD
      `784067377`: **1,260 PASS, 0 regressions** (DIFF 66, EXITDIFF 2, BUILDFAIL
      293, REFUSED 6,318); its nine transitions are exactly iterations 371–374
      and the baseline is re-baselined from it. Iteration 378 converts a REFUSED
      program into a PASS (Hash min_by/max_by over a provably non-empty hash: 1
      REFUSED→PASS), so the next adoption should read **1,261**. Iteration 379
      adds one more (a local bound from IO#read asserts at a nil-unsafe use: 1
      BUILDFAIL→PASS), so it should read **1,262 PASS, BUILDFAIL 291, REFUSED
      6,318**. Iteration 380 adopts run `20261031-090731` at HEAD `666354fa3`:
      **1,262 PASS, 0 regressions** (DIFF 66, EXITDIFF 2, BUILDFAIL 291,
      REFUSED 6,318); its three transitions are exactly iterations 375, 378 and
      379 and the baseline is re-baselined from it. Iteration 384 converts one
      build error into a named refusal (`succ` on a yield whose blocks answer a
      Symbol), so the run at HEAD should read **1,262 PASS, BUILDFAIL 290,
      REFUSED 6,319**. Iteration 385 adopts run `20261031-100955` at HEAD
      `29cb3ad8d`: **1,262 PASS, 0 regressions** (DIFF 66, EXITDIFF 2, BUILDFAIL
      290, REFUSED 6,319); its only transition is iteration 384 and the baseline
      is re-baselined from it. Iteration 386 adds one PASS (IO#pid answers Ruby's
      nil after its closed-stream check: 1 BUILDFAIL→PASS), so the next adoption
      should read **1,263 PASS, BUILDFAIL 289, REFUSED 6,319**. Iteration 389
      adds one more (`Dir#pos = 0`: 1 BUILDFAIL→PASS), so the next adoption
      should read **1,264 PASS, BUILDFAIL 288, REFUSED 6,319**. Iteration 390
      adopts run `20261031-121604` at HEAD `577052bb8`: **1,264 PASS, 0
      regressions** (DIFF 66, EXITDIFF 2, BUILDFAIL 288, REFUSED 6,319); its two
      transitions are iterations 386 and 389 and the baseline is re-baselined
      from it. Iteration 391 adds one PASS (IO#pwrite and IO#seek answer Ruby's
      values: 1 BUILDFAIL→PASS), so the next adoption should read **1,265 PASS,
      BUILDFAIL 287, REFUSED 6,319**. Iteration 392 converts one build error into
      a named refusal (a bang mutator on an untracked array element), so it
      should read **1,265 PASS, BUILDFAIL 286, REFUSED 6,320**. Iteration 395
      adopts run `20261031-131033` at HEAD `5cbc0b0e2`: **1,265 PASS, 0
      regressions** (DIFF 66, EXITDIFF 2, BUILDFAIL 286, REFUSED 6,320); its two
      transitions are iterations 391–392 and the baseline is re-baselined from
      it. Iteration 396 adds two PASSes (a namespaced superclass is carried into
      the header: 1 BUILDFAIL→PASS and 1 REFUSED→PASS, with three
      REFUSED→BUILDFAIL exposures), so the next adoption should read **1,267
      PASS, BUILDFAIL 288, REFUSED 6,315**. Iteration 399 lands the three-piece
      nested-class boxing rung (1 BUILDFAIL→PASS), so the next adoption should
      read **1,268 PASS, BUILDFAIL 287, REFUSED 6,315**. The fifth upstream sync
      then re-baselines **1,314 PASS / BUILDFAIL 363 / REFUSED 7,375** over
      9,159 programs (run `20261031-174500`), and iteration 400 lands
      String#scan on the mutable-String representation (13 scan-subject
      BUILDFAIL→PASS, `test_issue_2912` BUILDFAIL→PASS,
      `test_string_scan_block_kept_mutation` REFUSED→PASS, six
      REFUSED→BUILDFAIL exposures), so the next adoption should read **1,329
      PASS, BUILDFAIL 355, REFUSED 7,368**. Iteration 401 adds four more
      (instance-variable SpStr mutators dispatch at run time: the ivar scan
      exposure plus `test_issue_3227_cross_method`,
      `test_scan_ivar_subject_method_in_block` and
      `test_share_strings_rule_locals` REFUSED→PASS, with two
      REFUSED→BUILDFAIL exposures and the boxed-element class test refused by
      name so no new DIFF lands), so the next adoption should read **1,333
      PASS, BUILDFAIL 356, REFUSED 7,363**. Iteration 402 adds one more (an
      SpStr pushed into a boxed carrier is boxed through `sp_store_any` and an
      SpStr `sp_box` overload: `test_scan_paren_subject_kept_match`
      BUILDFAIL→PASS, no regressions, no new DIFF), so the next adoption should
      read **1,334 PASS, BUILDFAIL 355, REFUSED 7,363**. Iteration 403 adds one
      more (a getter returning an SpStr ivar joins the mutator dispatch:
      `test_scan_call_subject_mutated_in_block` BUILDFAIL→PASS, no regressions,
      no new DIFF), so the next adoption should read **1,335 PASS, BUILDFAIL
      354, REFUSED 7,363**. Iteration 404 adds two more (an SpStr-array
      parameter pins its `Array(SpStr)` annotation and the call site's empty
      literal: both `scan_param_subject_*` BUILDFAIL→PASS, no regressions, no
      new DIFF), so the next adoption should read **1,337 PASS, BUILDFAIL 352,
      REFUSED 7,363**. Iteration 405 adds one more (an exception's mutable
      message keeps its identity through an alias-proofed constructor+to_s
      rewrite: `test_scan_subject_exception_to_s` BUILDFAIL→PASS, no
      regressions, no new DIFF), so the next adoption should read **1,338 PASS,
      BUILDFAIL 351, REFUSED 7,363**. Iteration 406 adds three more (a safe
      first local assignment is hoisted out of a protected begin body so
      rescue/ensure see it non-nil, and the SpStr scan helper now re-snapshots
      per match so equal-length in-place mutation is visible:
      `test_ivar_nil_guard_reads_slot_not_hold`,
      `test_scan_param_subject_implicit_calls` and
      `test_ensure_runs_on_return` BUILDFAIL→PASS, no regressions, no new
      DIFF), so the next adoption should read **1,341 PASS, BUILDFAIL 348,
      REFUSED 7,363**. Iteration 407 adds one more (a zero-argument getter over
      a POLY ivar is recognised as a boxed value, so `Holder.new.poly.n`
      dispatches: `test_bundle_classd_51` BUILDFAIL→PASS, no regressions, no
      new DIFF), so the next adoption should read **1,342 PASS, BUILDFAIL 347,
      REFUSED 7,363**. Iteration 408 adds one more (a literal handed to a
      widening parameter honours the analyzer's `poly_array_pin` and is built as
      the boxed carrier: `test_array_param_push_beside_user_shift`
      BUILDFAIL→PASS, no regressions, no new DIFF), so the next adoption should
      read **1,343 PASS, BUILDFAIL 346, REFUSED 7,363**. Iteration 409 adds
      three more (a boxed-array call site widens its callee parameter and
      `Array.new(n, scalar)` in a `ret_poly_array_pin` method emits the boxed
      carrier: `test_typed_array_into_mutated_poly_param` BUILDFAIL→PASS and the
      two `typed_array_kept_by_ivar_*` REFUSED→PASS, plus one
      BUILDFAIL→REFUSED, no regressions, no new DIFF), so the next adoption
      should read **1,346 PASS, BUILDFAIL 344, REFUSED 7,362**. Iteration 410
      adds two more (a class-value literal read folds to the class constant:
      `test_exception_accessor_dispatch_class` and
      `test_exception_subclass_allocate_override` BUILDFAIL→PASS, no
      regressions, no new DIFF), so the next adoption should read **1,348 PASS,
      BUILDFAIL 342, REFUSED 7,362**. Iteration 411 adopts run
      `20261101-000720` (1,346 PASS / DIFF 105 / BUILDFAIL 344 / REFUSED 7,362,
      0 regressions): its 33 transitions are exactly iterations 400–409 (32
      PASS gains and one BUILDFAIL→REFUSED), the baseline is re-baselined, and
      iteration 410's two PASSes land after it, so HEAD reads 1,348. Iteration
      412 adds two more (multi-line `if`/`case` operands and index receivers are
      parenthesized, and a conditional poly-hash receiver takes the boxed-key
      read with Ruby's missing-key nil:
      `test_hash_literal_conditional_receiver_key` and
      `test_identity_conditional_poly_arms` BUILDFAIL→PASS, no regressions, no
      new DIFF), so the next adoption should read **1,350 PASS, BUILDFAIL 340,
      REFUSED 7,362**. Iteration 413 adds one more (a heterogeneous literal
      reaching a mutating parameter is boxed, with block writes and the
      constructor ivar-store flow accounted for and `sp_concat_any` snapshotting
      its source: `test_poly_array_concat_unshift_rindex` BUILDFAIL→PASS, six
      baselined PASSes hold, two REFUSED→BUILDFAIL exposures, no regressions,
      no new DIFF), so the next adoption should read **1,351 PASS, BUILDFAIL
      341, REFUSED 7,360**. Iteration 414 adds two more (String#getbyte through
      a runtime dispatch that also beats a user class's name stand-down:
      `test_poly_dispatch_arity_mismatch_collision` BUILDFAIL→PASS and
      `test_source_encoding_latin1_literal` REFUSED→PASS, one
      REFUSED→BUILDFAIL exposure, no regressions, no new DIFF), so the next
      adoption should read **1,353 PASS, BUILDFAIL 341, REFUSED 7,358**. Iteration
      415 adopts run `20261101-012456` (1,353 PASS / DIFF 105 / BUILDFAIL 341 /
      REFUSED 7,358, 0 regressions): its 10 transitions are exactly iterations
      410–414 (seven PASS gains and three REFUSED→BUILDFAIL exposures), the
      baseline is re-baselined, and HEAD now equals the adopted counts.
      Iteration 416 adds one more (a local with exactly one unconditional write
      to a provably non-nil value short-circuits `||`, and a bare nilable reader
      asserts in a guarded arm: `test_and_arm_returns_nil` BUILDFAIL→PASS, no
      regressions, no new DIFF), so the next adoption should read **1,354 PASS,
      BUILDFAIL 340, REFUSED 7,358**. Iteration 417 adds one more (an endless
      `initialize` counts as assigning its ivars, through the parentheses the
      assignment is wrapped in: `test_ivar_write_value_ptr_array`
      BUILDFAIL→PASS, no regressions, no new DIFF), so the next adoption should
      read **1,355 PASS, BUILDFAIL 339, REFUSED 7,358**. Iteration 418 adds nine
      more (class-body `include Comparable` spells the generic type argument or
      a Ruby-faithful raising spaceship, `include Math` is emitted, and a user
      module's `.class` renders Module: seven REFUSED→PASS plus two
      BUILDFAIL→PASS, with one REFUSED→BUILDFAIL exposure and the four
      divergence-prone Comparable programs left refused), so the next adoption
      should read **1,364 PASS, BUILDFAIL 338, REFUSED 7,350**. Iteration 419
      adds one more (a user-class comparator for `sp_cmp_any`: every top-level
      class whose `<=>` returns an Integer gets a specific `sp_cmp_user`
      overload, the generic keeps Ruby's ArgumentError, and a Comparable class
      with subclasses may now include it — `test_issue_3188` REFUSED→PASS, two
      REFUSED→BUILDFAIL exposures, no regressions, no new DIFF), so the next
      adoption should read **1,365 PASS, BUILDFAIL 340, REFUSED 7,347**. Iteration
      420 adopts run `20261101-014921` (1,365 PASS / DIFF 105 / BUILDFAIL 340 /
      REFUSED 7,347, 0 regressions): its 15 transitions are exactly iterations
      416–419 (eight REFUSED→PASS, four BUILDFAIL→PASS, three
      REFUSED→BUILDFAIL exposures), the baseline is re-baselined, and HEAD now
      equals the adopted counts. Iteration 421 adds one more (min/max on a local
      bound to a non-empty array literal emits the native `T?` form, rejecting
      any local a later call drains: `test_issue_3319_comparable_mixed_sort`
      BUILDFAIL→PASS, no regressions, no new DIFF), so the next adoption should
      read **1,366 PASS, BUILDFAIL 339, REFUSED 7,347**. Iteration 422 adds one
      more (a call whose tail iterator contains a non-nil valued break asserts
      at an operand use: `test_valued_break_deep` BUILDFAIL→PASS, no
      regressions, no new DIFF), so the next adoption should read **1,367 PASS,
      BUILDFAIL 338, REFUSED 7,347**. Iteration 423 adds three more (a user class
      whose emitted name is remapped is now spelled through
      `cr_class_type_name` in `cr_map_type`/`cr_array_elem_type`:
      `test_case_when_class_scalar_predicate`, `test_map_obj_array_poly_field`
      and `test_setter_value_nil_int_param_returned` BUILDFAIL→PASS, no
      regressions, no new DIFF), so the next adoption should read **1,370 PASS,
      BUILDFAIL 335, REFUSED 7,347**. Iteration 424 adds one more (yield asserts
      a nilable reader/getter so the block parameter stays concrete:
      `test_setter_value_temp_many_inlines` BUILDFAIL→PASS, no regressions, no
      new DIFF), so the next adoption should read **1,371 PASS, BUILDFAIL 334,
      REFUSED 7,347**. Iteration 425 adopts run `20261101-024715` (1,371 PASS /
      DIFF 105 / BUILDFAIL 334 / REFUSED 7,347, 0 regressions): its six
      transitions are exactly iterations 421–424 (all BUILDFAIL→PASS), the
      baseline is re-baselined, and HEAD now equals the adopted counts. Iteration
      426 adds one more (String#swapcase! on a definite SpStr goes through a
      gated in-place helper: `test_bang_result_through_shared_handle`
      BUILDFAIL→PASS, no regressions, no new DIFF), so the next adoption should
      read **1,372 PASS, BUILDFAIL 333, REFUSED 7,347**. Iteration 427 adds one
      more (a nilable non-Bool left of `&&` emits `(left ? right : nil)` so the
      falsy path is nil, not the left's truthy type:
      `test_nil_time_return_narrow_logic` BUILDFAIL→PASS, no regressions, no new
      DIFF), so the next adoption should read **1,373 PASS, BUILDFAIL 332,
      REFUSED 7,347**. Iteration 428 adds two more (a union element `<<`/`concat`
      is split at the call site, and an ivar assigned an array literal of mutable
      SpStrs is declared `Array(SpStr)`:
      `test_append_hash_literal_through_untyped_index` and
      `test_append_through_reader_reached_twice` BUILDFAIL→PASS, no regressions,
      no new DIFF), so the next adoption should read **1,375 PASS, BUILDFAIL
      330, REFUSED 7,347**. Iteration 429 adds one more (a String pushed into an
      `Array(SpStr)` is wrapped, and `puts` on an SpStr takes the String
      overload's trailing-newline rule: `test_issue_3298` BUILDFAIL→PASS, no
      regressions, no new DIFF), so the next adoption should read **1,376 PASS,
      BUILDFAIL 329, REFUSED 7,347**. Iteration 430 adopts run
      `20261101-035803` (1,376 PASS / DIFF 105 / BUILDFAIL 329 / REFUSED 7,347,
      0 regressions): its five transitions are exactly iterations 426–429 (all
      BUILDFAIL→PASS), the baseline is re-baselined, and HEAD now equals the
      adopted counts. Iteration 431 adds one more (IO#isatty is translated as
      `tty?`: `test_io_stdout_tty_chain` BUILDFAIL→PASS, no regressions, no new
      DIFF), so the next adoption should read **1,377 PASS, BUILDFAIL 328,
      REFUSED 7,347**. Iteration 432 adds one more (`match?` on a poly receiver
      goes through a runtime dispatch that reuses `sp_match_p` and falls back to
      the receiver's own method: `test_boxed_match_user_method` BUILDFAIL→PASS,
      no regressions, no new DIFF), so the next adoption should read **1,378
      PASS, BUILDFAIL 327, REFUSED 7,347**. Iteration 433 adds one more
      (Time#getgm/getutc are translated as `to_utc`:
      `test_time_predicates_getgm` BUILDFAIL→PASS, no regressions, no new DIFF),
      so the next adoption should read **1,379 PASS, BUILDFAIL 326, REFUSED
      7,347**. Iteration 434 adds one more (File.pipe? accepts a path or an open
      IO through a gated helper: `test_file_pipe_io_operand` BUILDFAIL→PASS, no
      regressions, no new DIFF), so the next adoption should read **1,380 PASS,
      BUILDFAIL 325, REFUSED 7,347**. Iteration 435 adopts run
      `20261101-050157` (1,380 PASS / DIFF 105 / BUILDFAIL 325 / REFUSED 7,347,
      0 regressions): its four transitions are exactly iterations 431–434 (all
      BUILDFAIL→PASS), the baseline is re-baselined, and HEAD now equals the
      adopted counts. Iteration 436 adds one more (`to_i` on a yield-bound local
      goes through `sp_to_i_any`, which now answers nil as 0:
      `test_block_next_value_join` BUILDFAIL→PASS, no regressions, no new DIFF).
      Iteration 437 fixes the mixed String/SpStr literal seams of
      `test_issue_3227_container` (element size, `sort` via `sp_cmp_any`,
      `String#*` via `sp_str_mul`, `.class` via `sp_class_of_mut`; all gated;
      BUILDFAIL→PASS, no regressions, no new DIFF). Iteration 438 guards a
      `concat` whose operand local is bound to a user method with a nil tail
      (`test_array_concat_nil_operand` BUILDFAIL→PASS, exactly one manifest
      row, no regressions, no new DIFF), so the next adoption should read
      **1,383 PASS, BUILDFAIL 322, REFUSED 7,347**. Iteration 439 lets a stored
      blockless `select`/`reject` be driven by `.with_index { }` through the
      hash-iter desugar's written-once/read-once local resolution
      (`test_stored_filter_enumerator_with_index` BUILDFAIL→PASS, exactly one
      manifest row, no regressions, no new DIFF), so the next adoption should
      read **1,384 PASS, BUILDFAIL 321, REFUSED 7,347**. Iteration 440 spells
      `Range#sort_by` (Crystal's Range has neither `sort` nor `sort_by`) as
      `(recv).to_a.sort`/`.sort_by { }`, drops the block Ruby's `to_a` ignores
      and names the blockless value's `.class` Enumerator
      (`test_range_blockless_sort_by_enumerator` BUILDFAIL→PASS, exactly one
      manifest row, no regressions, no new DIFF), so the next adoption should
      read **1,385 PASS, BUILDFAIL 320, REFUSED 7,347**. Iteration 441 drops a
      block handed to `to_a`/`entries` (Ruby never calls one; Crystal's
      `to_a(&)` maps), which fixes the blockless `each_with_index` chain
      (`test_each_with_index_to_a_ignores_block` DIFF→PASS, exactly one
      manifest row, no regressions), so the next adoption should read
      **1,386 PASS, DIFF 104 (13 fixable), BUILDFAIL 320, REFUSED 7,347**.
      Iteration 442 answers Ruby's `negative array size` text for a dynamic
      two-argument `Array.new` through a gated `sp_arr_new` helper that takes
      both operands (Ruby evaluates the fill before the check too)
      (`test_array_new_size_before_literal_fill` DIFF→PASS, two manifest rows,
      no regressions), so the next adoption should read **1,387 PASS, DIFF 103
      (12 fixable), BUILDFAIL 320, REFUSED 7,347**. Iteration 443 routes the
      boxed `to_i` arm through the same Ruby-faithful scan the typed one uses
      (a single `_` between digits is read), tagging `sp_int_scan` on
      `uses_to_i_any` (`test_boxed_string_to_i_cruby` DIFF→PASS, nine manifest
      rows, no regressions), so the next adoption should read **1,388 PASS,
      DIFF 102 (11 fixable), BUILDFAIL 320, REFUSED 7,347**. Iteration 444
      adopts run `20261101-120700`: **1,388 PASS / DIFF 102 / BUILDFAIL 320 /
      REFUSED 7,347**, its eight transitions exactly iterations 436–443, 0
      regressions, the baseline re-baselined and the three DIFF→PASS inventory
      rows removed. Iteration 445 appends an Integer to a mutable String as its
      CODEPOINT (a gated `sp_str_chr_of` spelling Ruby's range and RangeError
      text, for `<<` and `concat`), which fixes two programs
      (`test_string_lshift_int_codepoint` and `test_poly_string_append_integer`
      DIFF→PASS, three manifest rows, no regressions), so the next adoption
      should read **1,390 PASS, DIFF 100 (10 fixable), BUILDFAIL 320, REFUSED
      7,347**. Iteration 448 applies Ruby's negative-index rule (and its
      IndexError text) to `String#insert` on a mutable String through a gated
      `sp_mut_insert` (`test_string_replace_prepend_insert_clear` DIFF→PASS,
      four manifest rows, no regressions), so the next adoption should read
      **1,391 PASS, DIFF 99 (9 fixable), BUILDFAIL 320, REFUSED 7,347**.
      Iteration 449 adopts run `20261101-131056`: **1,391 PASS / DIFF 99 /
      BUILDFAIL 320 / REFUSED 7,347**, its three transitions exactly iterations
      445 and 448 (all DIFF→PASS), 0 regressions, the baseline re-baselined and
      the three inventory rows removed. Iteration 450 materializes a Hash
      argument of `zip` as its Ruby pair array and takes the padding form
      (`test_array_zip_empty_hash_arg` DIFF→PASS, exactly one manifest row, no
      regressions), so the next adoption should read **1,392 PASS, DIFF 98
      (8 fixable), BUILDFAIL 320, REFUSED 7,347**. Iteration 451 learns
      multi-directive `%p` formats (`cr_fmt_p_inspect`), reads a `%p` argument
      nil-tolerantly and lets a PRINTED array literal hold nil elements
      (`test_optional_float_operand_hold` DIFF→PASS, four manifest rows, no
      regressions), so the next adoption should read **1,393 PASS, DIFF 97
      (7 fixable), BUILDFAIL 320, REFUSED 7,347**. Iteration 452 routes a
      one-argument `%` whose argument is a nilable global through a gated
      `sp_percent_any` (Ruby's `%p`, and nil as Ruby's format takes it)
      (`test_optional_format_operand_hold` DIFF→PASS, one manifest row, no
      regressions), so the next adoption should read **1,394 PASS, DIFF 96
      (6 fixable), BUILDFAIL 320, REFUSED 7,347**. Iteration 453 keeps the
      mutable-String handle when a `to_s` argument lands in a
      `String | SpStr` parameter (`sp_mut_to_s`; a no-op mutator still answers a
      fresh `""`), fixing `test_route_bang_to_s_arg` DIFF→PASS with one
      manifest row and no regressions, so the next adoption should read
      **1,395 PASS, DIFF 95 (5 fixable), BUILDFAIL 320, REFUSED 7,347**.
      Iteration 454 adopts run `20261101-141218`: **1,395 PASS / DIFF 95 /
      BUILDFAIL 320 / REFUSED 7,347**, its four transitions exactly iterations
      450–453 (all DIFF→PASS), 0 regressions, the baseline re-baselined and the
      four inventory rows removed. Iteration 455 makes a numeric `==`/`!=`
      delegate to the other operand's `==` (CRuby's `Integer#==` for a
      non-Numeric), fixing `test_primitive_eq_user_class` DIFF→PASS with one
      manifest row and no regressions, so the next adoption should read
      **1,396 PASS, DIFF 94 (4 fixable), BUILDFAIL 320, REFUSED 7,347**.
      Iteration 456 makes a program-defined `Class#===` decide every class test
      (the reopening module extends itself and `K === v` calls it instead of the
      narrowing fold), fixing `test_static_class_test_on_array_class_eqq`
      DIFF→PASS with one manifest row and no regressions, so the next adoption
      should read **1,397 PASS, DIFF 93 (3 fixable), BUILDFAIL 320, REFUSED
      7,347**. Iteration 461 adopts run `20261101-153116`: **1,397 PASS /
      DIFF 93 / BUILDFAIL 320 / REFUSED 7,347**, its two transitions exactly
      iterations 455 and 456 (both DIFF→PASS), 0 regressions, the baseline
      re-baselined and the two inventory rows removed; iteration 459's
      `yield.slice!` gain landed after it, so HEAD expects **1,398 PASS**,
      DIFF 93, BUILDFAIL 319, REFUSED 7,347. Iteration 462 answers
      `Klass.superclass` as a class value through the existing de-mangler (a
      comparison operand keeps its old path), giving three gains
      (`test_class_superclass` REFUSED→PASS and two BUILDFAIL→PASS) with four
      manifest rows and no regressions, so the next adoption should read
      **1,401 PASS, DIFF 93 (3 fixable), BUILDFAIL 317, REFUSED 7,346**.
      Iteration 463 answers `Klass.ancestors` as an array of class values (the
      demangled chain plus Kernel/BasicObject; a class whose chain includes or
      prepends a module keeps the old path), fixing
      `test_class_paren_superclass` REFUSED→PASS with two manifest rows and no
      regressions, so the next adoption should read **1,402 PASS, DIFF 93
      (3 fixable), BUILDFAIL 317, REFUSED 7,345**. Iteration 465 adopts run
      `20261101-170453`: **1,402 PASS / DIFF 93 / BUILDFAIL 317 / REFUSED
      7,345** with a clean inventory (`inventory_rc 0`), its five transitions
      exactly iterations 459 and 462–463 (all gains), 0 regressions, the
      baseline re-baselined. Iteration 466 opens a QUALIFIED class declaration
      (`class D::Foo` inside `module B`) inside its declaring module, so the
      declaration matches the path every use site spells (the class table's
      `enclosing_class` comes from the qualified name) —
      `test_nested_class_inherits_outer_same_name` BUILDFAIL→PASS with two
      manifest rows and no regressions, so the next adoption should read
      **1,403 PASS, DIFF 93 (3 fixable), BUILDFAIL 316, REFUSED 7,345**.
      Iteration 467 makes that reopening follow the declaring type's kind
      (`class A` for a class, `module N` for a module) —
      `test_module_relative_constant_path` BUILDFAIL→PASS with one manifest row
      and no regressions, so the next adoption should read **1,404 PASS, DIFF 93
      (3 fixable), BUILDFAIL 315, REFUSED 7,345**. Iteration 471 adopts run
      `20261101-182517`: **1,404 PASS / DIFF 93 / BUILDFAIL 315 / REFUSED
      7,345** with a clean inventory, its two transitions exactly iterations
      466–467 (both BUILDFAIL→PASS), 0 regressions, the baseline re-baselined.
      Iteration 472 sorts a Hash's `[key, value]` pairs through a gated
      `sp_sort_any` dispatch (an `Array(T)` keeps the native `sort`; the pair
      form uses `sp_cmp_any` so an incomparable pair raises ArgumentError) —
      `test_yield_receiver_sort_reverse_site_kinds` BUILDFAIL→PASS with five
      manifest rows and no regressions, so the next adoption should read
      **1,405 PASS, DIFF 93 (3 fixable), BUILDFAIL 314, REFUSED 7,345**.
      Iteration 474 lands the parked zero-argument `String.new` rung as a whole
      (an empty mutable String; the empty-literal element pin spells a mutable
      element `SpStr` and the push wraps a plain String; a String mutator
      answers its receiver; the `String | SpStr` parameter marking reaches a
      fixpoint and marks a FORWARDING parameter; `String#bytes` on a mutable
      receiver), giving **11 gains (4 DIFF→PASS, 7 REFUSED→PASS) with 0 PASS
      regressions and 0 other moves** over a 31-program manifest delta — so the
      next adoption should read **1,416 PASS, DIFF 89 (3 fixable), BUILDFAIL
      314, REFUSED 7,338** (the driver's full run must confirm). Iteration 475
      adopts run `20261101-193803`: **1,405 PASS / DIFF 93 / BUILDFAIL 314 /
      REFUSED 7,345**, its single transition exactly iteration 472 (a poly
      `sort` answers a Hash's pairs), 0 regressions, the baseline re-baselined;
      iteration 474's eleven-gain rung landed after it, so HEAD reads **1,416**.
      Iteration 479 closes the last fixable `string-faces` DIFF: `String#swapcase`
      now applies FULL case mapping (the emitted helper flipped each character
      with Crystal's simple `Char` mapping, so `"ß"` stayed `"ß"` instead of
      `"SS"` and `"İ"` lost the combining dot), fixing
      `test_string_case_map_default_i` DIFF→PASS with a 31-program `swapcase`
      subset gaining exactly that one and losing nothing (all five baselined
      PASSes hold, no new DIFF); the titlecase (`Lt`) residual is recorded in the
      experiment note, so the next adoption should read **1,417 PASS, DIFF 88
      (2 fixable)**, BUILDFAIL 314, REFUSED 7,338.
      Iteration 480 rebuilds the frontier from the corpus run's first-obstacle
      logs (keyword/rest parameters: 540 of 551 sole-obstacle; freeze/frozen?:
      133 of 133) and lands `frozen?` as a STATIC answer — `true` for the
      immediate kinds, `false` for every other kind whose answer is static once
      the program is known to contain no `freeze` call, with String/Range/Regexp,
      poly and boxed receivers deliberately left refused. One REFUSED→PASS
      (`test_issue_3004`) and two REFUSED→BUILDFAIL exposures over the
      50-program `frozen?` subset; manifest delta exactly those three programs.
      The same iteration measured and REVERTED rest-parameter support (2 PASS vs
      11 REFUSED→BUILDFAIL and 5 timeouts over 157 programs). So the next
      adoption should read **1,418 PASS, DIFF 88 (2 fixable)**, BUILDFAIL **316**,
      REFUSED **7,335**.
      Iteration 481 fixes the one-argument `Array.new(n)`: the emitted program was
      a bare `Array.new(n)` (Crystal cannot infer `Array(T)`), and neither
      `Array(Int64).new(n)` (zeros) nor `Array(T).new(n)` (a capacity hint, size
      0) is Ruby's n-nil fill — so it goes through `sp_arr_new(n,
      SpValue.new(nil))`, the Ruby-faithful constructor that also answers
      `negative array size`. Two BUILDFAIL→PASS (`test_array_new_bare_receiver`,
      `test_bundle_poly_b1`), so the next adoption should read **1,420 PASS,
      DIFF 88 (2 fixable)**, BUILDFAIL **314**, REFUSED **7,335**. The same
      iteration re-measures the sole-obstacle histogram CORRECTLY (iteration
      480's aggregation counted only first obstacles): 2,024 sole-obstacle
      programs, headed by class-body statements (155), poly/unknown ivars (144),
      immutable-String `<<` (95), lambda/proc (77), pattern matching (70) and
      64-bit overflow (57); keyword/rest parameters are 32, not 540.
      Iteration 482 maps `each_with_index` through the enum passthrough (it was
      missing, so even a plain Array's `each_with_index` was refused), gated to
      Array/Range receivers, with a value-position temp so the receiver is
      answered once (Ruby answers the receiver, Crystal nil). Manifest delta 12
      programs: **6 REFUSED→PASS**, 3 REFUSED→DIFF (inventory rows owed to the
      next adoption) and 3 REFUSED→BUILDFAIL exposures, so the next adoption
      should read **1,426 PASS, DIFF 91 (2 fixable)**, BUILDFAIL **317**,
      REFUSED **7,323**.
      Iteration 483 models Ruby's self-returning iterators with a CONDITIONAL
      break: `(t = recv; hit = false; v = t.each { …; hit = true; break 9 };
      hit ? v : t)`, with the block's own break sites setting the flag, gated to
      blocks that do not always break, calls the analyzer left poly, and values
      that are merely rendered. `test_valued_break_recv` REFUSED→PASS (one of
      iteration 482's owed DIFF rows), manifest delta two programs, so the next
      adoption should read **1,427 PASS, DIFF 90 (2 fixable)**, BUILDFAIL
      **317**, REFUSED **7,323**.
      Iteration 484 widens the slice/combinatorial enumerator guard to
      `ty_is_obj_array` (an array of user objects kept Ruby's `each_entry`, which
      Crystal does not define); manifest delta is one program, which moves to its
      next seam, so the counts stay at **1,427 / DIFF 90 / BUILDFAIL 317 /
      REFUSED 7,323**. It also records three measured dead ends for the
      immutable-String `<<` bucket (its container-element form already works; the
      Struct-member case needs a value-model change; `Hash.new(default)` is always
      left poly).
      Iteration 485 makes a Struct member constructed with a mutable String a
      mutable slot: `cr_ivar_is_spstr` reads the `S.new(...)` call sites (a Struct
      has no user-written `initialize` to track), the synthesized constructor
      spells `String | SpStr`, and a zero-argument member read is recognized as an
      SpStr (a program-defined method of the same name shadows it). Two
      REFUSED→PASS (`test_attr_assign_value_shared_string`,
      `test_struct_member_block_param_store`), so the next adoption should read
      **1,429 PASS, DIFF 90 (2 fixable)**, BUILDFAIL **317**, REFUSED **7,321**.
      Iteration 486 teaches the tracking that a SETTER assignment's value is its
      argument (`(o.a = s) << "1"` appends to `s`), fixing
      `test_attr_assign_value_interp_order` REFUSED→PASS with a one-program
      manifest delta, so the next adoption should read **1,430 PASS, DIFF 90
      (2 fixable)**, BUILDFAIL **317**, REFUSED **7,320**.
      Iteration 487 emits `String#dup` as the shared-mutable `SpStr` buffer when
      the bound local is a receiver of a String mutator (the parked rung, gated so
      a copy treated as a String keeps its old spelling): one REFUSED→PASS
      (`test_strbuf_local_fresh_rewrite`) and three REFUSED→BUILDFAIL exposures
      (a `(SpStr | String | Nil)` parameter receiving an Integer, `gsub` with a
      `Regex | String` union argument, unary minus on a String), so the next
      adoption should read **1,431 PASS, DIFF 90 (2 fixable)**, BUILDFAIL **320**,
      REFUSED **7,316** — the three exposures are the next items. Run
      `20261102-063120` is now adopted at exactly that count (**1,431 PASS / DIFF
      90 / BUILDFAIL 320 / REFUSED 7,316**, 0 regressions against the 1,405
      baseline): the baseline is re-baselined in place (35 changed status rows)
      and the inventory is clean at 90 rows (1 fixable, 68 structural, 21
      environmental; the two new DIFFs — `test_hash_nil_key_local_copy` and
      `test_nested_table_iter` — are both measured nil-extension rungs). The
      three exposures are the next items. Iteration 488 closes the first of those
      three: Ruby's unary minus on a String is the operand itself for an
      immutable String (Ruby answers a frozen deduplicated copy; the frozen bit
      and the dedup identity stay unmodelled) and `(recv).to_s` for a mutable
      `SpStr`, and the build error it hid a second seam — `String#[]=` with an
      integer index outside `[-size, size]` must raise `IndexError` naming the
      ORIGINAL index, where `SpStr#[]=` clamped — so a single-INTEGER store on a
      mutable String now goes through a gated `sp_mut_aset` bounds check. Manifest
      delta is exactly four programs (the target plus the three baselined PASSes
      that store through an integer index on a mutable String), the target
      BUILDFAIL→**PASS** byte-identical and the other three held on a targeted
      subset, no new DIFF, so the next adoption should read **1,432 PASS, DIFF
      90**, BUILDFAIL **319**, REFUSED **7,316**. Iteration 489 triaged the 14
      programs whose only obstacle is an assignment in an expression position:
      assignment chains and control-predicate bindings each hide a semantic gap
      (nil-extension gap reads; the regexp `^`/`$` line-anchor dialect) and stay
      refused, while a PARENTHESISED binding as an argument or as a wider
      assignment's value is clean — `s << (s = +"b")` and `$g = (t = s)` now
      translate, with the global-slot pre-pass looking through the binding and
      `cr_scan_is_spstr` answering for an `String | SpStr` global read. Manifest
      delta is exactly three programs, all gains
      (`test_string_receiver_snapshot_copy`,
      `test_string_global_after_mutations`,
      `test_string_global_identity_after_mutations` REFUSED→PASS), 0 new DIFF,
      so the next adoption should read **1,435 PASS, DIFF 90**, BUILDFAIL
      **316**, REFUSED **7,313**. (STATE's `gsub(*args)` item was measured and
      is a multi-rung program: Ruby's blockless `gsub` answers an Enumerator the
      backend does not model.) Iteration 490 adds Time's four exact accessor
      aliases (`gmt?`→`utc?`, `tv_sec`→`to_unix`, `tv_usec`/`tv_nsec` on the
      `usec`/`nsec` arms) behind a `TY_TIME` receiver: `test/time_subsec_utc`
      REFUSED→PASS, while `test/time_in_container_accessors` (refused only on
      `tv_sec`) moves to its next seam `Time#to_r` and is a recorded Rational
      debt; the same turn measured and REJECTED an `Array#append`→`push` rename
      (1 PASS / 9 exposures over the 51 programs mentioning `.append`), so the
      next adoption should read **1,436 PASS, DIFF 90**, BUILDFAIL **320**,
      REFUSED **7,311**. Iteration 491 closes iteration 487's second `String#dup`
      exposure: the `String | SpStr` parameter prune now unmarks (and refuses by
      name) every DEFINITE non-String kind — Integer, Float, Symbol, Bool, a
      container, a Time — where before only user objects were covered, so five
      programs turn BUILDFAIL→REFUSED. The measured trap: a naive extension
      refused the baselined PASS `test_primitive_eq_user_class`, whose narrowed
      `Sp_Box#==(other : (String | SpStr)?)` still answers a primitive operand
      through Crystal's generic `Object#==`; `==`/`!=` call sites are skipped for
      that reason. Five BUILDFAIL→REFUSED, 0 PASS lost, 0 new DIFF, so the next
      adoption should read **1,436 PASS, DIFF 90**, BUILDFAIL **315**, REFUSED
      **7,316**. Iteration 492 spells Ruby's `Comparable#between?(min, max)`
      (`self >= min && self <= max` after evaluating the receiver and both
      bounds) through a gated `sp_between?` whose compares use the existing
      `sp_cmp_any` — Ruby's `<=>` semantics — so a UNION bound (`Int64 | String`)
      still works, with the nil test placed exactly where Ruby's compare would
      run (the first compare's false short-circuits first). It gives **4
      REFUSED→PASS** (`test_issue_2961`, `test_issue_3170`,
      `test_str_between_nil_bound`, `test_time_between_clamp`) and 2
      REFUSED→BUILDFAIL exposures that move to their next seam
      (`String#clamp` with a union bound; `Time + Time`); the same turn measured
      the M2 `fixable` `array-index-semantics` row as needing BOTH a
      parenthesised-sequence gap receiver and a nilable-ivar gap model. So the
      next adoption should read **1,440 PASS, DIFF 90**, BUILDFAIL **317**,
      REFUSED **7,310**. Iteration 493 closes the union-bound `clamp` seam that
      `between?` uncovered: Ruby's `clamp` compares through `<=>` (Crystal's
      `Comparable#clamp` demands one comparable type, so a `String | Int64` bound
      does not compile), checks `min > max` first, and treats a nil bound as "no
      bound" — now a gated `sp_clamp_any` plus `String?`-bound `sp_clamp_str`,
      and `sp_cmp_user` renders Ruby's comparison-error text (the right operand
      by VALUE for the immediate kinds, by class name otherwise).
      `test_str_between_boxed_bound` REFUSED→PASS; its 34-program manifest delta
      re-ran through the corpus harness with 23 PASSes held, 5 gains and no
      changed BUILDFAIL/DIFF row, so the next adoption should read **1,441
      PASS, DIFF 90**, BUILDFAIL **317**, REFUSED **7,309**. Iteration 494
      lands Time arithmetic: Ruby reads the operand as an EXACT NUMBER (`t + t`
      raises TypeError `time + time?`, `t + "x"` `can't convert String into an
      exact number`, `u - t` is the FLOAT seconds between the instants, `t ± 60`
      shifts and keeps a fraction), while Crystal's `Time#+` takes only a
      `Time::Span` and has no `Time + Time`; each static shape now has its own
      gated helper with a concrete return type (so `(u - t).to_i` stays an
      Integer). `test_time_operand_type_errors` REFUSED→PASS with a two-program
      manifest delta (the other, `test_time_to_f_nanosecond_count`, keeps its
      BUILDFAIL on an unrelated `NoMethodError` seam), so the next adoption
      should read **1,442 PASS, DIFF 90**, BUILDFAIL **317**, REFUSED **7,308**.
      Iteration 495 names Ruby's per-thread storage (`Thread.current[:k]` and its
      store) as a refusal — Crystal's Thread has no such map — turning two
      BUILDFAILs into honest refusals, after measuring and reverting three other
      rungs: `Integer#pred` (0 PASS, 1 new DIFF on the parked 64-bit promote
      family), the `NoMethodError` helper seam (builds, then DIFFs on CRuby's
      `Float#to_s` text), and a `Sp_` rename for user classes named
      `Channel`/`Slice` (the constructor site still spells the bare generic). So
      the next adoption should read **1,442 PASS, DIFF 90**, BUILDFAIL **315**,
      REFUSED **7,310**. Iteration 496 gives `<=>` Ruby's Integer-or-nil answer
      for a nil or boxed operand (a gated `sp_cmp_nil_any`: 0 for two nils, nil
      when either is nil, otherwise `sp_cmp_any` or nil where it would raise):
      **4 REFUSED→PASS** with 4 REFUSED→BUILDFAIL exposures recorded as debt; a
      `<=>` inside a sort/min/max block keeps its refusal because a MUTATING
      comparator observes CRuby's comparison order. So the next adoption should
      read **1,446 PASS, DIFF 90**, BUILDFAIL **319**, REFUSED **7,302**.
      Iteration 497 spells the comparator overload for a reopened `class Integer`
      through Crystal's native `Int` (the declaration's own spelling), removing a
      latent `undefined constant Integer` in the emitted `sp_cmp_user`; the
      program still stops on its next seam, so the counts are unchanged and the
      other two `<=>` exposures are sized in STATE (CRuby's `rb_invcmp` protocol;
      a Time arm in the SpValue `Raw` union). Iteration 498 names a `<=>` on a
      NILABLE receiver with a user-class operand (Ruby's nil arm plus
      `rb_invcmp`), turning one BUILDFAIL into an honest refusal, and sizes the
      `share_strings_boxed_puts` pieces and the analyzer-gated fixed-arity splat
      rung. So the next adoption should read **1,446 PASS, DIFF 90**, BUILDFAIL
      **318**, REFUSED **7,303**. Iteration 499 adds an SpStr arm to the
      `sp_puts` Array flattener (Crystal's generic `puts` always appends a
      newline; Ruby suppresses it for a string that already ends with one),
      closing a latent divergence over 6 programs with no status move.
      Iteration 500 lands `test_share_strings_boxed_puts` (BUILDFAIL→PASS) in four
      measured pieces: `dup` of a `||` default is the mutable buffer, a method
      whose tail is that buffer answers an SpStr, a render-only parameter drops
      its `String | SpStr` mark (monomorphizing per call site) instead of being
      refused, and `puts` on such a parameter asks a gated `sp_puts_val` that
      keeps Ruby's trailing-newline rule. Manifest delta is exactly that one
      program, so the next adoption should read **1,447 PASS, DIFF 90**,
      BUILDFAIL **317**, REFUSED **7,303**. Iteration 501 lands CRuby's
      `rb_invcmp` protocol for `String#<=>` with a foreign operand (`to_str`
      coercion, else the operand compares itself and the answer is negated and
      normalised; nil when it has no `<=>`), plus Ruby's ArgumentError for an
      ordered comparison with a non-String — two gated helpers, and
      `test_string_cmp_object_operand` BUILDFAIL→PASS with a one-program
      manifest delta, so the next adoption should read **1,448 PASS, DIFF 90**,
      BUILDFAIL **316**, REFUSED **7,303**. Iteration 502 lands the first slice of
      the `multi-assign with a non-local target` bucket: one level of nested
      targets with all-local leaves is destructured statically out of the RHS
      array literal (a temp per element, in Ruby's order, exact types), so
      `test_string_nested_masgn_target` REFUSED→PASS with a one-program manifest
      delta and the next adoption should read **1,449 PASS, DIFF 90**, BUILDFAIL
      **316**, REFUSED **7,302**. Iteration 503 measured the INDEX-target masgn
      (`r[0], r[1] = ...`) and reverted it: Crystal's `Array#[]=` does not append
      at index == size and Ruby's store also PADS WITH NILS past the end, which is
      the parked nil-extension rung — landing it would have turned three REFUSED
      programs into DIFFs. That rung is now the largest coherent representation
      item left. Iteration 504 re-attempted the shape with the length simulated
      statically (replace below the length, append AT it, refuse past it) and
      measured that the arm cannot fire until the ANALYZER's lowering of a masgn's
      index stores into `[]=` call nodes BESIDE the MultiWriteNode is understood
      (they are siblings, so an ancestor test does not exclude them); reverted
      with no source change. Iteration 505 lands the stdlib-collision rename for
      a user class named `Channel` — the declaration plus the `sp_box` helper,
      the const path and (the site iteration 495 missed) the CONSTRUCTOR
      receiver, which reaches the constant read through `cr_emit_expr`'s
      `NK_ConstantReadNode` case — for **3 REFUSED→PASS** with a four-program
      manifest delta; `Slice` was measured too and excluded (one exposure), so the
      next adoption should read **1,452 PASS, DIFF 90**, BUILDFAIL **316**,
      REFUSED **7,299**. Iteration 506 measured `Integer#step`'s self-return and
      its non-numeric step operand across four spellings and reverted them all:
      each gave either a BUILDFAIL exposure or a new DIFF (the keyword
      `step(by:, to:)` form is claimed by a special arm before the self-return
      wrap, and the wrapped call must re-emit both keywords). Iteration 507 lands
      both pieces — the non-numeric step operand's ArgumentError and the
      `tap`-wrapped keyword spelling (only for a block that cannot break) — for
      **2 PASS** (`test_step_boxed_operands` BUILDFAIL→PASS and
      `test_yield_block_tail_num_iter` DIFF→PASS), with its inventory row owed to
      the next adoption, so the next adoption should read **1,454 PASS, DIFF 89**,
      BUILDFAIL **315**, REFUSED **7,299**. Iteration 508 names `Array#insert`'s
      real blocker (Ruby grows the array and pads nils; Crystal's insert takes one
      value and reads negative indexes differently) and parks three items in
      BLOCKERS: emitting `Array#insert` (nil-extension), the multi-assign INDEX
      targets (the analyzer lowers the masgn's index stores into `[]=` call
      siblings), and a mutating-`map` SEGFAULT (`test_obj_array_map_element_root`).
      Iteration 509 fixes that crash: a `map`/`each` whose block MENTIONS the
      receiver in a length-changing call walks the live array through the gated
      `sp_map_live`/`sp_each_live` (a `while i < a.size` loop), which turns
      `test_obj_array_map_element_root` DIFF→PASS with a one-program manifest
      delta (the arm is ARRAY-only after a measured trap that broke two Hash
      `each` PASSes), so the next adoption should read **1,455 PASS, DIFF 88**
      (2 rows owed), BUILDFAIL **315**, REFUSED **7,299**. Iteration 510 allows
      `super` in a user EXCEPTION class's `initialize` (the emitted header has a
      Crystal superclass from `cr_exception_superclass`) behind two measured
      guards (no `super` from another method, no override of
      message/to_s/inspect/==/!=), and passes the RUBY class name as the message
      for a bare `raise` of a builtin that rides a differently-named Crystal
      class — **9 REFUSED→PASS** with 5 REFUSED→BUILDFAIL exposures and 0 DIFF,
      so the next adoption should read **1,464 PASS, DIFF 88**, BUILDFAIL **320**,
      REFUSED **7,285**. Iteration 511 attempted the union-receiver `map`/`each`
      exposure with an `sp_map_any`/`sp_each_any` kind dispatch and reverted it:
      the gate moved 29 programs with a PASS regression, and Crystal cannot
      express the catch-all's block arity (`&block` is zero-argument; a `forall`
      variable cannot be introduced by a block restriction), so the shape needs a
      per-kind call-site `case`. Iteration 512 built that `case` (probed: Crystal
      narrows a union member in `when Array`) and reverted it too: over the same
      29-program set it gave 11 BUILDFAIL / 9 DIFF / 9 PASS, because a union that
      contains a HASH lands in the `else` arm. Both spellings fail for one root
      cause — the emitter does not know the emitted union's MEMBERS — now parked in
      BLOCKERS with the unblock (carry the member list and emit one arm per
      member). Iteration 513 closes a LATENT divergence with the safe half of the
      nil-extension rung: a store whose literal index equals the receiver's literal
      length is Ruby's append, and Crystal's `Array#[]=` raises there, so it is now
      emitted as `recv << value` (gated on a single literal write and no other
      mutator or callee hand-off); the manifest is unchanged because no corpus
      program emits the shape. Iteration 514 gives `Exception#message`/`to_s`
      Ruby's answer for a message-less exception (the class name) and makes the
      read non-nil, verified over all 100 affected programs with 0 PASS
      regressions and 0 new DIFF; `test_exception_message_nul` moves to
      `detailed_message`. Iteration 515 built that `detailed_message` helper
      (Ruby 3.2's `"<message> (<ClassName>)"`) and reverted it: both affected
      programs then DIFF on the CLASS NAME alone, because `raise StandardError` is
      emitted as `Exception.new(...)`. It is now parked in BLOCKERS together with
      its unblock, a per-name exception class (an unconditional runtime edit that
      wants a full-run rung). Run `20261102-161018` is now adopted at exactly
      **1,464 PASS / DIFF 88 / EXITDIFF 2 / BUILDFAIL 319 / REFUSED 7,286**
      (0 regressions against the 1,431 baseline, 47 forward transitions), the
      baseline is re-baselined from it and the two owed inventory rows are
      removed (88 classified rows: 1 fixable, 66 structural, 21 environmental).
      Iteration 517 audited the remaining frontier and found every item PARKED with
      its measured blocker and cheapest unblock in BLOCKERS.md (per-name exception
      class, union-member list, nil-extension, builtin class values, masgn
      index-store lowering in the analyzer, class-body two-phase emission); no
      source change. Iteration 518 FIXES the driver's reported regression
      (`test_exception_own_to_s`: PASS→BUILDFAIL): iteration 514's
      `message`/`to_s` fallback wrapped a user `to_s` that answers a Symbol
      because its guard could not see the override; it is now claimed only when no
      method of that name exists anywhere, restoring the 1,464-PASS baseline
      (verified over the whole 100-program affected set with zero transitions).
      Iteration 519 lands the per-name exception class as a GATED `SpNamedError`:
      a mapped builtin raise carries its Ruby name, so `e.class`,
      `detailed_message` and the message fallback answer Ruby's name (plus a
      `nil?`-only message fallback and an `sp_exc_eq` for Exception#==). Two
      BUILDFAIL→PASS with a 100-program manifest delta re-run in full and no
      regression, so the next adoption should read **1,466 PASS, DIFF 88**,
      BUILDFAIL **317**, REFUSED **7,286**. Iteration 520 measured the modifier
      `rescue` StandardError filter (a re-raise guard with `sp_std_error?`) and
      parked it: the emitter cannot answer a user exception class's RUBY ancestry
      because every class has the same Crystal base and `ClassInfo.parent` is -1
      for a builtin parent — the unblock is to record that parent name. Iteration
      521 lands it WITHOUT an analyzer change (the class's `class X < Parent`
      header in the AST supplies the Ruby parent name): a modifier `rescue` now
      re-raises a non-StandardError exception, so
      `test_modifier_rescue_standard_error` is DIFF→PASS with a one-program
      manifest delta and its inventory row owed, so the next adoption should read
      **1,467 PASS, DIFF 87**, BUILDFAIL **317**, REFUSED **7,286**. Iteration 522
      applies the same rule to the BLOCK form of `rescue` (a bare clause re-raises
      a non-StandardError exception through the same `sp_std_error?` helper),
      probe-verified with no corpus emission change. Run `20261102-174632` is now
      adopted at **1,468 PASS / DIFF 86 / EXITDIFF 2 / BUILDFAIL 317 / REFUSED
      7,286** (0 regressions against 1,464; 4 gains, including an uncredited
      `test_raise_reraise_in_def`), the baseline re-baselined in place and the two
      owed inventory rows removed (86 rows: 1 fixable, 64 structural, 21
      environmental). Iteration 524 built the `Array#insert(index, obj)` helper
      and reverted it: over the four `insert` programs it buys 0 PASS and costs 2
      exposures (none reaches it as its last blocker), and its past-the-end case
      needs the nil-extension rung. Iteration 525 lands the class-body statement
      rung as a two-phase DETACH (Pass 1 records, Pass 2 reopens the type at the
      class statement's position), gated off include/prepend/extend and method
      VERSIONS — **3 REFUSED→PASS** with 1 exposure, so the next adoption should
      read **1,471 PASS, DIFF 86**, BUILDFAIL **318**, REFUSED **7,282**. Iteration
      526 removes that rung's single exposure: a top-level method named like a
      Crystal macro (`record`) is refused by name after measuring that the broader
      list and a `class_id`-based top-level test each broke baselined PASSes — the
      rung now reads 3 PASS / 0 exposures, so the next adoption should read
      **1,471 PASS, DIFF 86**, BUILDFAIL **317**, REFUSED **7,283**. Iteration 527
      closes a latent divergence in the same area: a nil-gap store behind a
      parenthesised SEQUENCE receiver is now seen by the pre-pass, so `a` widens to
      `Array(T?)` and the store pads like Ruby (probe-verified, no corpus emission
      change). Iteration 528 completes that M2 `fixable` row: a COMPUTED integer
      index counts as a hole, `cr_seq_local_read` climbs `<<`/`push`, a
      lone-statement parentheses body is read, dead desugar-left nodes are
      ignored, and the IVAR gap model widens `@a = [..]` + a past-the-end store
      (`Array(T?)`, `[...] of T?`, `sp_arr_gap_store` with an `Int32` overload) —
      **1 DIFF→PASS** over a 10-program manifest delta with no regression and no
      new DIFF, so the next adoption should read **1,472 PASS, DIFF 85 (0
      fixable)**, BUILDFAIL **317**, REFUSED **7,283**, and the stale inventory
      row for that program is removed there. Iteration 529 closes the catch rung's
      last translation seam: `sum` on a boxed catch value opens the box and folds
      through `sp_add_any` (a `catch_boxed` local pin plus a
      `uses_sum_boxed_any`-gated `sp_sum_boxed(v : SpValue)` overload) —
      **1 BUILDFAIL→PASS**, manifest delta exactly that program, 0 regressions,
      so the next adoption should read **1,473 PASS, DIFF 85**, BUILDFAIL
      **316**, REFUSED **7,283**. Iteration 530 rewrites `return` inside an
      `ensure` as a raise the wrapper answers, and puts the ensure on a begin of
      its own whenever the clauses have both an `else` and an `ensure` (measured:
      Crystal 1.21 skips the ensure entirely when that else raises) —
      **1 BUILDFAIL→PASS** (`test_else_runs_ensure`) plus a `$!` print-argument
      nil fix, manifest delta four programs, 0 regressions over a 176-program
      begin/ensure/rescue subset, so the next adoption should read **1,474 PASS,
      DIFF 85**, BUILDFAIL **315**, REFUSED **7,283**. Iteration 531 attaches a
      program class whose Ruby parent is StopIteration to the runtime's synthetic
      class (the header spells `< StopIteration` and a conditional reopen adds
      Ruby's `result` accessor) — **1 BUILDFAIL→PASS**, manifest delta exactly
      that program, 0 regressions over an 18-program exception-subclass subset,
      so the next adoption should read **1,475 PASS, DIFF 85**, BUILDFAIL **314**,
      REFUSED **7,283**. Iteration 532 measured the typed-Hash widening (boxing
      every poly-typed non-empty literal: 35 programs, +3 PASS but 7
      PASS→BUILDFAIL and 2 PASS→DIFF) and reverted it, landing instead a NAMED
      REFUSAL gated on the callee parameter's `push_widened` evidence —
      **2 BUILDFAIL→REFUSED**, manifest delta exactly those two programs, 0
      regressions over all 587 hash-named programs, so the next adoption should
      read **1,475 PASS, DIFF 85**, BUILDFAIL **312**, REFUSED **7,285**.
      Iteration 533 adopts run `20261102-230352`: **1,475 PASS / DIFF 85 (0
      fixable) / EXITDIFF 2 / BUILDFAIL 312 / REFUSED 7,285**, 0 regressions
      against the 1,468 baseline, its nine transitions exactly iterations 525 and
      528–532 (seven PASS gains, two refusals); the baseline is re-baselined
      (9,159 rows, order preserved) and the stale
      `test_array_pad_through_sequence_receiver` inventory row is removed.
      Iteration 534 implements the spelled-out rung instead of refusing it: the
      caller's hash takes the boxed spelling when the callee's BODY stores into
      the parameter (`cr_scan_hash_arg_boxing` + `cr_callee_stores_into_param`,
      the poly_hashes pin for a literal-backed local) — **1 BUILDFAIL→PASS** with
      the 532 refusal lifted, manifest delta 5 programs, 0 PASS regressions, so
      the next adoption should read **1,476 PASS, DIFF 85**, BUILDFAIL **313**,
      REFUSED **7,283** (BUILDFAIL +1: the two lifted refusals are honest
      BUILDFAILs at their real next seam). Iteration 535 measured the rung those
      two programs need and REVERTED it (no source change): their hash parameter
      is `TY_POLY` (the scalar a disagreeing parameter collapses to), boxing the
      call site there makes the program build but crash in `sp_add_any`, and
      boxing the operand breaks the concrete instantiation because the body is
      monomorphized per call site; the honest refusal cannot fire because the
      emitter boxes the value for another call site. The unblock is one emitted
      spelling per poly-hash parameter (the parked boxed-container model), now
      recorded in BLOCKERS. Iteration 536 lands the IO readiness rung:
      `wait_readable`/`IO.select` through a hand-written `poll(2)` binding (the
      stdlib binds neither usable `poll` nor a working `select` path), the
      pipe-tuple receiver predicate for `sync`/`write`, and `eql?`/`equal?` on a
      nilable receiver through `sp_eql`/`sp_ident` — **2 BUILDFAIL→PASS**
      (`test_handle_nil_equality`, `test_io_pipe_sync_write`), manifest delta 5
      programs, 0 regressions over all 828 IO-named programs, so the next
      adoption should read **1,478 PASS, DIFF 85**, BUILDFAIL **311**, REFUSED
      **7,283**. Iteration 537 measured the ARRAY twin of 534's rung and reverted
      it (no source change): a parameter whose call sites disagree collapses to
      the poly scalar, where the scan skips it and the body's raw `push` would
      not type check even if the argument were boxed — the same boxed-container
      model blocker, now recorded with its array side in BLOCKERS. Iteration 538
      asserts at the `message`/`to_s` read of a rescue variable bound by more than
      one clause of the same chain (`g->dup_rescue`; Crystal types the shared
      local `T?`) — **1 BUILDFAIL→PASS**, manifest delta exactly that program, 0
      regressions over all 93 `*rescue*` programs, so the next adoption should
      read **1,479 PASS, DIFF 85**, BUILDFAIL **310**, REFUSED **7,283**. (The
      driver's run `20261103-000556` is CORRUPTED — its results/gate/meta files
      are 0 bytes after a server restart — and must be re-run before adopting.)
      Iteration 539 teaches `String#setbyte` on the mutable-String model: the
      write is the value's LOW BYTE, the answer is the ARGUMENT, a negative index
      counts from the end, the `IndexError` text names the ORIGINAL index, and the
      length is the byte SIZE (a NUL-prefixed buffer works) — a gated
      `sp_str_setbyte` seeks in the `SpStr`'s buffer, a generic `is_a?(SpStr)` arm
      covers the `String | SpStr` receivers the narrow gate measured at 0 PASS,
      and `cr_local_write_is_spstr_reader` follows a local whose single write is a
      reader of a mutable-string ivar. **2 REFUSED→PASS**
      (`test_reader_read_only_no_copy`, `test_setbyte_handle_in_place`) and 4
      REFUSED→BUILDFAIL exposures; manifest delta exactly six programs, so the
      next adoption should read **1,481 PASS, DIFF 85**, BUILDFAIL **314**,
      REFUSED **7,277**. Iteration 540 passes a mutable String HASH KEY by value:
      Ruby's `Hash#[]=` duplicates and freezes a String key and every lookup
      compares by content, so `(key).to_s` is exactly Ruby's key — a
      `cr_str_keyed_hash(TyKind)` gate now names the kinds spelled
      `Hash(String, V)` and the index READ and STORE sites convert a definite
      `SpStr` key (the boxed spellings are untouched). The hand-patched emitted
      `.cr` was measured byte-identical to CRuby first, the manifest delta is
      exactly one program, and it goes **REFUSED→PASS**
      (`test_hash_key_mutate_rehash`), so the next adoption should read **1,482
      PASS, DIFF 85**, BUILDFAIL **314**, REFUSED **7,276**. Iteration 541 claims
      `a[i] **= v` on a FLOAT element carrier: Ruby's `Float#**` and Crystal's
      are the same double-precision power, so `TY_FLOAT_ARRAY` receivers take the
      native compound assignment — an INTEGER carrier keeps the refusal (`1 << 63`
      / `2 ** 64` are Bignums in Ruby, wrap or raise in Crystal's Int64). The
      `Packed`-rename + union-`bytes` variant was measured first and REVERTED (it
      turns `test_embedded_nul_promoted_handle` BUILDFAIL→DIFF: its `"\0" * 8` is
      an immutable String, the parked mutability model), as was the whole
      bitwise/shift operator family (no extra gain). Manifest delta is exactly one
      program, which goes **REFUSED→PASS**
      (`test_index_op_write_int_operand_float_elem`), so the next adoption should
      read **1,483 PASS, DIFF 85**, BUILDFAIL **314**, REFUSED **7,275**.
      Iteration 542 teaches the SpStr parameter marking to follow a READER of a
      mutable-string ivar: `cr_scan_ivar_written_spstr` walks the ivar's own
      write nodes inside the receiver's class chain (so the forwarding
      constructor `@buf = buf` is answered from the call-site walk's source
      order) and `cr_scan_call_returns_spstr_ivar` accepts a declared reader or a
      hand-written single-ivar body — `Ctx#initialize(buf : String | SpStr)` and
      `@buf : String | SpStr` now carry the live handle. Manifest delta is
      exactly one program, which goes **REFUSED→PASS**
      (`test_self_new_pins_its_own_class`), so the next adoption should read
      **1,484 PASS, DIFF 85**, BUILDFAIL **314**, REFUSED **7,274**. Iteration 543
      answers `Enumerator#size` from the traced source: `f = [1,2,3].each` then
      `f.size` is the WHOLE collection in Ruby, while Crystal's lazy
      `Iterator#size` counts what is left — `cr_local_single_write_value` traces
      the local to its blockless `each`, and the source (a single-write local, an
      ivar read, a literal or a constant) is re-evaluated. Manifest delta is
      exactly one program, which goes **DIFF→PASS**
      (`test_poly_enumerator_size`, byte-identical to CRuby), so the next
      adoption should read **1,485 PASS, DIFF 84** (1 inventory row owed),
      BUILDFAIL **314**, REFUSED **7,274**. Two attempts were measured and
      reverted: materializing the blockless pair Enumerator (blocked by a
      pre-existing `each_with_index` `Int32` index typing bug) and the SpStr
      marking fixpoint (no measured program needs it). Iteration 544 then closes
      that pair-Enumerator family with three measured pieces: the `*_with_index`
      index is bound through `i = __spwiN.to_i64` (Crystal yields Int32, Ruby's
      index is an Integer; 35 programs re-emitted with 0 transitions), a
      value-position blockless pair chain materializes into the runtime
      `Enumerator` (`peek`/`rewind`/whole-collection `size`), and `map`/`collect`
      on such a chain is made EAGER (`.to_a`) as Ruby's is. Measured over all 37
      changed programs: `test_with_index_enumerator` **BUILDFAIL→PASS** and
      `test_enumerator_with_index_gc` **DIFF→PASS**, 0 regressions, so the next
      adoption should read **1,487 PASS, DIFF 83** (2 inventory rows owed),
      BUILDFAIL **313**, REFUSED **7,274**. The driver's full run
      `20261103-110723` (at the iteration-543 HEAD) is then ADOPTED: **1,485
      PASS / DIFF 84 / EXITDIFF 2 / BUILDFAIL 312 / REFUSED 7,276**, 0
      regressions against the 1,475 baseline, its 14 transitions exactly
      iterations 534–543 (nine gains and four `setbyte` exposures); the baseline
      is re-baselined in place and the stale `test_poly_enumerator_size` row is
      removed (84 classified rows: 0 fixable, 63 structural, 21 environmental).
      Iteration 544's two gains landed after the run, so HEAD expects **1,487
      PASS, DIFF 83** (1 row owed), BUILDFAIL **311**, REFUSED **7,276**.
      Iteration 546 then makes `Dir#entries`/`#children` REWIND the handle first
      (Ruby answers the whole listing even at EOF, while Crystal reads from the
      current position and answers nothing after an `each`): manifest delta is
      exactly one program, which goes **DIFF→PASS**
      (`test_dir_handle_objects`, byte-identical to CRuby), so the next adoption
      should read **1,488 PASS, DIFF 82** (2 rows owed), BUILDFAIL **311**,
      REFUSED **7,276**. Iteration 547 makes a user exception class's `to_s` read
      the INTERNAL Crystal `@message` and fall back to `sp_ruby_class_name(self)`
      on nil: Ruby's `Exception#to_s` ignores a program-defined `#message`, so
      `class G < StandardError; def message; "msg"; end` interpolates as "G".
      Manifest delta is 39 programs (every emitted user exception class without
      its own `to_s`); all 39 were re-run and the only transition is the target
      **DIFF→PASS** (`test_exception_interpolated_user_to_s`, byte-identical to
      CRuby), 0 regressions, so the next adoption should read **1,489 PASS, DIFF
      81** (3 rows owed), BUILDFAIL **311**, REFUSED **7,276**. Iteration 548
      answers `.class` on a BUILTIN module as Module (Ruby's module metaclass
      name; Crystal spells it Class) for the names that are modules in both
      languages (`Comparable`, `Enumerable`, `Math`, `GC`, `Process`, `Signal`),
      with a user class of the same name still winning — manifest delta exactly
      one program, which goes **DIFF→PASS**
      (`test_class_named_like_builtin_module_path`), so the next adoption should
      read **1,490 PASS, DIFF 80** (4 rows owed), BUILDFAIL **311**, REFUSED
      **7,276**. Iteration 549 widens the RANGE-index nilable read to a String
      receiver: Ruby's `String#[range]` answers nil when the range starts outside
      `[-len, len]`, and Crystal's `String#[]?` agrees on all six probed shapes
      while `[]` raises — manifest delta 6 programs, the only transition being
      `test_int_min_range_begin` **DIFF→PASS**, 0 regressions, so the next
      adoption should read **1,491 PASS, DIFF 79** (5 rows owed), BUILDFAIL
      **311**, REFUSED **7,276**. Iteration 550 makes a builtin class constant
      STORED IN a literal (`{ "a" => Integer }`, `[String, Integer]`) a Ruby class
      VALUE through the `SpClassName` shim, complementing `cr_core_class_name`
      with the Ruby core CLASS names (a user class wins; hash KEYS stay out): the
      container then renders Ruby's names (`Integer`, `Array`) instead of
      Crystal's (`Int`, `Array(T)`). Manifest delta is exactly one program,
      `test_class_in_collection` **DIFF→PASS** (byte-identical to CRuby), 0
      regressions, so the next adoption should read **1,492 PASS, DIFF 78** (6
      rows owed), BUILDFAIL **311**, REFUSED **7,276**. The driver's delta run
      `20261103-125748` (at the iteration-548 HEAD) is then ADOPTED: **1,490 PASS
      / DIFF 80 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**, 0 regressions
      against the 1,485 baseline, its 5 transitions exactly iterations 544–548
      (`test_with_index_enumerator` BUILDFAIL→PASS and four DIFF→PASS); the
      baseline is re-baselined in place and the four stale inventory rows the run
      named are removed (80 classified rows: 0 fixable, 60 structural, 20
      environmental). Iterations 549–550 landed after the run, so HEAD expects
      **1,492 PASS, DIFF 78** (2 rows owed), BUILDFAIL **311**, REFUSED **7,276**.
      Iteration 552 makes `uniq` on an array literal of one user class that
      overrides only `==` dedupe by IDENTITY (Ruby's `Object#eql?`), through a
      gated `sp_uniq_ident`: the first attempt at the shared `sp_eql` fallback was
      measured over 26 changed programs and reverted (three baselined PASSes went
      DIFF — Crystal `Regex` and the emitted Struct are References too, and a
      class defining `eql?` keeps its own answer). Manifest delta is exactly one
      program, which goes **DIFF→PASS** (`test_issue_2884`), so the next adoption
      should read **1,493 PASS, DIFF 77** (3 rows owed), BUILDFAIL **311**,
      REFUSED **7,276**. Iteration 553 makes `TrueClass === x` /
      `FalseClass === x` EXACT tests (`x == true` / `x == false`): the emitter
      maps both classes to Crystal's `Bool`, so `Bool === x` answered true for
      either boolean. Manifest delta is exactly one program, `test_issue_2966`
      **DIFF→PASS**, so the next adoption should read **1,494 PASS, DIFF 76** (4
      rows owed), BUILDFAIL **311**, REFUSED **7,276**. Iteration 554 folds
      `rand` over a statically EMPTY integer range (a literal, or a local whose
      only write is one) to `nil`, as CRuby answers, where Crystal raises
      `Invalid range`; manifest delta exactly one program, `test_issue_3221`
      **DIFF→PASS**, so the next adoption should read **1,495 PASS, DIFF 75** (5
      rows owed), BUILDFAIL **311**, REFUSED **7,276**. (The turn also corrected
      iteration 553's residual note: `x.is_a?(TrueClass)` is already folded.)
      The driver's delta run `20261103-134719` (at the iteration-553 HEAD) is then
      ADOPTED: **1,494 PASS / DIFF 76 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED
      7,276**, 0 regressions against the 1,490 baseline, its 4 transitions exactly
      iterations 549–553 (all DIFF→PASS); the baseline is re-baselined in place
      and the four stale inventory rows the run named are removed (76 classified
      rows: 0 fixable, 56 structural, 20 environmental). Iteration 554 landed after
      the run, so HEAD expects **1,495 PASS, DIFF 75** (1 row owed), BUILDFAIL
      **311**, REFUSED **7,276**. Iteration 556 measured the builtin-class VALUE
      surface (`.class` of a container value) twice and reverted both attempts
      (no source change): the shape is REFUSED at HEAD on the comparison line, a
      container-literal fold had a manifest delta of ZERO programs and turned
      that refusal into a wrong answer, and exempting comparison operands just
      restored the refusal. The correct fix is the parked class-value model,
      which is also what `test_root_constant_shadowed_by_module`'s second seam
      (a class constant in a method VALUE position) needs. Iteration 557 binds a
      ONE-parameter block over a Hash as Ruby's `[key, value]` Array (Crystal
      yields a Tuple, whose inspect rendered `{"x", 1}`): the pair-yielding
      iterators (`each`, `map`, `select`, `reject`, `each_pair`, `sort_by`,
      `min_by`, `max_by`, `filter_map`) destructure the Tuple and rebuild the
      Array at the top of the body. Manifest delta is exactly one program, which
      goes **DIFF→PASS** (`test_issue_2873`), so the next adoption should read
      **1,496 PASS, DIFF 74** (2 rows owed), BUILDFAIL **311**, REFUSED **7,276**.
      Iteration 558 closes 557's residual — the same one-parameter pair block
      over a POLY/UNKNOWN receiver — with a run-time Tuple test
      (`x.is_a?(Tuple) ? [x[0], x[1]] : x`, resolved per instantiation): manifest
      delta 22 programs, **ZERO transitions** over all 22 through the corpus
      harness, probe byte-identical to CRuby, so a latent divergence is closed
      with no corpus move and the counts stay at **1,496 PASS, DIFF 74**.
      Iteration 559 spells Ruby's rule that `Exception#message` IS `#to_s`: an
      exception class that defines `to_s` but not `message` now emits
      `def message; to_s; end`, so a non-String `to_s` answers `message` with the
      same value (`test_exception_nonstring_message`) where Crystal's internal
      field was used. Manifest delta is 5 programs with **2 DIFF→PASS**
      (`test_exception_nonstring_message`, `test_call_plan_renderer_result`) and
      three held PASSes (including 547's and 518's canaries), so the next adoption
      should read **1,498 PASS, DIFF 72** (4 rows owed), BUILDFAIL **311**,
      REFUSED **7,276**. The driver's delta run `20261103-143658` (at the
      iteration-558 HEAD) is then ADOPTED: **1,496 PASS / DIFF 74 / EXITDIFF 2 /
      BUILDFAIL 311 / REFUSED 7,276**, 0 regressions against the 1,494 baseline,
      its 2 transitions exactly iterations 554 and 557 (both DIFF→PASS); the
      baseline is re-baselined in place and the two stale inventory rows the run
      named are removed (74 classified rows: 0 fixable, 56 structural, 18
      environmental). Iteration 559's two gains landed after the run, so HEAD
      expects **1,498 PASS, DIFF 72** (2 rows owed), BUILDFAIL **311**, REFUSED
      **7,276**. Iteration 561 widens 559's per-class rule: ANY user exception
      class that does not define `message` emits `def message; to_s; end`, so a
      class with NEITHER override answers `to_s` (the synthesized class-name
      fallback) where Crystal's internal field was nil for a bare `raise A`.
      Manifest delta 34 programs, **ZERO transitions**, probe byte-identical to
      CRuby — a latent divergence closed, counts unchanged at **1,498 PASS, DIFF
      72**. Iteration 562 teaches `first(n)`/`last(n)` Ruby's negative-count
      semantics through a gated helper pair that raises
      `ArgumentError("negative array size")` and MATERIALIZES the answer (Crystal's
      `Iterator#first(n)` is lazy, which regressed two PASSes until `.to_a` was
      added; an `Array`-restricted form did not compile for the lazy receivers).
      Manifest delta is 21 programs, the target `test_poly_array_readers`
      **DIFF→PASS** with no regressions, so the next adoption should read
      **1,499 PASS, DIFF 71** (3 rows owed), BUILDFAIL **311**, REFUSED **7,276**.
      Iteration 563 gives Ruby's in-place filter answer in VALUE position: a
      `reject!`/`select!`/`filter!` answers nil when nothing was removed, spelled
      inline with temps that evaluate the receiver once (the statement form keeps
      the plain spelling, and `delete_if`/`keep_if` always answer the receiver in
      both languages). Manifest delta is exactly one program, which goes
      **DIFF→PASS** (`test_poly_filter_bang_stmt_block`), so the next adoption
      should read **1,500 PASS, DIFF 70** (4 rows owed), BUILDFAIL **311**,
      REFUSED **7,276**. The driver's delta run `20261103-152509` (at the
      iteration-563 HEAD) is then ADOPTED: **1,500 PASS / DIFF 70 / EXITDIFF 2 /
      BUILDFAIL 311 / REFUSED 7,276**, 0 regressions against the 1,496 baseline,
      its 4 transitions exactly iterations 559, 562 and 563 (all DIFF→PASS); the
      baseline is re-baselined in place and the four stale inventory rows the run
      named are removed (70 classified rows: 0 fixable, 51 structural, 19
      environmental, **0 rows owed**). HEAD equals the adopted run. Iteration 565
      attempted the regexp-error rung (`RegexpError` text from the repo's own
      engine for a literal `Regexp.new` pattern) and REVERTED it: the
      `sp_re_literal_error` call SEGFAULTS the compiler on the Crystal path
      (exit 139, before any emission) although the C emitter reaches the same
      function, so the unblock is a helper that initialises the engine — recorded
      with that measurement, counts unchanged at **1,500 PASS, DIFF 70**.
      Iteration 566 disproved two hypotheses for it (the node-table length was not
      the cause; an ISOLATED program linked against the same objects answers
      CRuby's exact text for `[invalid`, yet the same call at the top of
      `codegen_program_crystal` still crashes while the C target's `re_lit_index`
      succeeds in the same binary) — so the difference is compiler PROCESS STATE,
      and the unblock is a `sp_re_check_literal` helper called from `main` before
      codegen. Iteration 567 measured the auto-splat nil-fill
      (`test_block_autosplat`'s `triple`: a three-parameter block over 2-element
      elements, where Ruby binds `c = nil`) and REVERTED it: making the splat
      parameters nilable fixes the target but breaks **22 baselined PASSes** (every
      `each_slice`/`each_cons` window row needs concrete parameters), and keeping
      the assertions fires `.not_nil!` because `cr_target_all_nil_safe` calls the
      array-literal element use unsafe — so the rung needs that shared analysis
      first. Iteration 568 measured Float exponent padding (Ruby writes at least
      two exponent digits, Crystal one) and REVERTED it: the interpolation hook
      works and makes `test_interp_single_buffer` byte-identical, but the
      call-site `to_s`/`p`/`puts` hooks regress **19 programs** (the helper cannot
      stand in for the VALUE) — the padding needs a `to_s(io)`-level shim instead.
      Iteration 569 lands exactly that: a gated `struct Float64` reopen emits
      `to_s(io)` (Crystal's own text via `previous_def`, then a single-digit
      exponent padded to two) plus a no-arg `to_s`, once per program that renders a
      Float. Manifest delta 81 programs, the only transition being
      `test_interp_single_buffer` **DIFF→PASS** with zero regressions, so the next
      adoption should read **1,501 PASS, DIFF 69** (1 row owed), BUILDFAIL **311**,
      REFUSED **7,276**. Iteration 570 then teaches the same shim Ruby's
      fixed-vs-scientific rule (`scientific iff decpt < -3 || decpt > 16 ||
      (decpt == 16 && ndigits <= 16)`), derived from a 24-value CRuby probe:
      `test_float_to_s_fixed_1e15` **DIFF→PASS** with 0 regressions over the same
      81 programs, so the next adoption should read **1,502 PASS, DIFF 68** (2 rows
      owed), BUILDFAIL **311**, REFUSED **7,276**. Iteration 571 then lands the
      auto-splat nil-fill for `each` over pairs (567 had reverted it): the nil-use
      analysis accepts an array-literal element read that is STORED as a value, and
      a `splat` row whose method is `each` takes the `sp_masgn_at` destructure — 10
      changed programs, **2 DIFF→PASS** (`test_block_autosplat`,
      `test_nested_table_iter`) with 0 regressions, so the next adoption should read
      **1,504 PASS, DIFF 66** (4 rows owed), BUILDFAIL **311**, REFUSED **7,276**.
      (The driver's run `20261103-162333` was a NULL run: counts equal the adopted
      baseline with 0 transitions.) Iteration 572 made a third probe of the
      regexp-error rung and found the crash is a property of the PARSED PROGRAM:
      the engine answers CRuby's text from `main` before parsing and for a
      regexp-literal-only program, but SEGFAULTS on `test/regexp_error_catchable.rb`
      at every call site (a VALID pattern through the same engine works, so only the
      error path dies) — the pre-pass design cannot be exercised, and the next
      probe is named (no-handler vs handler on the same program). Iteration 573
      disproved that framing: the crash was a NULL field read (`nt_str(...,
      "unescaped")` is a regexp-node field, NULL on a `StringNode`, so
      `strlen(NULL)`), and with `content` + `nt_str_len` the engine works at the
      emitter. The `Regexp.new`/`Regexp.compile` literal arm now emits
      `raise(SpNamedError.new("RegexpError", "<engine text>"))` for a pattern the
      engine rejects — **3 DIFF→PASS** (`test_regexp_error_catchable`,
      `test_regex_posix_class`, `test_regexp_empty_group_quantified`) with 0
      regressions over the 6-program manifest delta, so the next adoption should
      read **1,507 PASS, DIFF 63** (7 rows owed), BUILDFAIL **311**, REFUSED
      **7,276**. Iteration 574 then closes the two lines 573 left in
      `test_regexp_control_escape`: the engine reads `\C-A`/`\c\n` as CRuby does,
      but Crystal's PCRE2 rejects the first and misreads the second, so a
      recognized `\cX`/`\C-X` in a `Regexp.new` literal is rewritten to the byte
      it names (the engine check still runs on the original and keeps its text in
      any `RegexpError`) — **1 DIFF→PASS**, manifest delta exactly that program,
      0 regressions, so the next adoption should read **1,508 PASS, DIFF 62**
      (8 rows owed), BUILDFAIL **311**, REFUSED **7,276**. Iteration 575 closes
      the other half of the same dialect work: a `Regexp.new` literal that is
      exactly one character class is flattened to the union Ruby reads (nested
      `[...]` dropped, `[.X.]`/`[=X=]` spliced in as members, POSIX brackets
      verbatim), so `test_regexp_class_open_bracket` is **DIFF→PASS** with 0
      regressions and the next adoption should read **1,509 PASS, DIFF 61**
      (9 rows owed), BUILDFAIL **311**, REFUSED **7,276**. Iteration 576 measured
      the queued regexp row as not closeable by a table (CRuby's `=~` on a `\K`
      pattern answers the attempt start while Crystal answers the post-`\K`
      start, and the pattern text is identical), and landed the setter-value
      family instead: a value-position setter assignment whose argument is NOT a
      pure read now emits `(<arg>).tap { |__spset| <recv>.x=(__spset) }`, so
      `bus.lines = maybe(n)` answers the argument once — `test_setter_value_oint_temp_per_call`
      **DIFF→PASS**, 7-program manifest delta re-run with 0 regressions, so the
      next adoption should read **1,510 PASS, DIFF 60** (10 rows owed),
      BUILDFAIL **311**, REFUSED **7,276**. Iteration 577 fixes the `String#scan`
      block form for a String pattern: the emitted block helper collected its
      entries and never yielded, so the block ran zero times and was never
      type-checked; it now yields (mirroring the Regex sibling),
      `cr_scan_nocap_pattern` reads a String literal (or a single-write local) as
      the verbatim regex Ruby converts it to, and `sp_scan_ruby_nocap` gains
      String-pattern overloads — `test_string_scan_literal` **DIFF→PASS**, 44
      non-REFUSED `scan` programs re-run with 0 regressions. The helpers are in
      the unconditional prelude, so all 1,883 emitted programs re-emitted and the
      next FULL run must re-baseline: it should read **1,511 PASS, DIFF 59**
      (11 rows owed), BUILDFAIL **311**, REFUSED **7,276**. Run
      `20261103-185540` (the driver's full run at the 577 HEAD) is then ADOPTED:
      **1,511 PASS / DIFF 59 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**, 0
      regressions against the 1,500 baseline, its 11 transitions exactly the owed
      rows; the baseline is re-baselined in place and the 11 stale inventory rows
      removed, leaving 59 classified rows (0 fixable, 44 structural, 15
      environmental). Iteration 579 measures CRuby's compensated float `sum`
      (Neumaier: `c += |sum| >= |x| ? (sum - t) + x : (x - t) + sum`, answer
      `sum + c`) and lands a gated `TY_FLOAT_ARRAY` arm emitting `sp_sum_f`:
      `test_array_sum_kahan` **DIFF→PASS**, 9-program manifest delta re-run with 0
      regressions, so the next adoption should read **1,512 PASS, DIFF 58**
      (1 row owed), BUILDFAIL **311**, REFUSED **7,276**. Iteration 580 enters
      from the sibling `test_array_sum_float_init` (whose empty-literal call
      `ai([])` emitted the boxed carrier against a monomorphized
      `Array(Int64)` signature): an empty array literal now takes the callee's
      own parameter type, and the block-fold arm of `sum` keeps a STRING seed
      (`sp_sum_block_seed`) instead of folding from Integer 0 —
      `test_reduce_seed_kinds` **BUILDFAIL→PASS**, 12-program manifest delta
      re-run with 0 regressions, so the next adoption should read **1,513 PASS,
      DIFF 58** (2 rows owed), BUILDFAIL **310**, REFUSED **7,276**. Iteration
      581 fixes the sibling row's remaining obstacle:
      `ai([1,2,3]).sum(0.0) { |x| ... }` bound `x` through `sp_unbox_i` while the
      identity forwarder `def ai(x); x; end` returns its concrete
      `Array(Int64)` parameter (`cr_call_param_array_ty` turns `widen_block`
      off for that shape) — `test_array_sum_float_init` **BUILDFAIL→PASS**,
      manifest delta exactly one program, so the next adoption should read
      **1,514 PASS, DIFF 58** (3 rows owed), BUILDFAIL **309**, REFUSED
      **7,276**. Iteration 582 then closes the last regexp row: a measured
      dialect pass over `Regexp.new` literals translates Ruby's unknown escapes
      (bare `\g`/`\p`/`\P` and in-class `\R`/`\K`/`\X` are letters, `\p{Word}` is
      `\p{Xwd}`, `\K` is dropped in a look-around and as the `=~` receiver), and
      the 573 guard now tells an engine GAP (`\X`, a property name PCRE2 carries)
      from a Ruby error — `test_regexp_unsupported_escapes` **DIFF→PASS**,
      manifest delta exactly one program, so the next adoption should read
      **1,515 PASS, DIFF 57** (4 rows owed), BUILDFAIL **309**, REFUSED **7,276**.
      Run `20261103-201552` (the driver's full run at the 582 HEAD) is then
      ADOPTED: **1,515 PASS / DIFF 57 / EXITDIFF 2 / BUILDFAIL 309 / REFUSED
      7,276**, 0 regressions against the 1,511 baseline, its four transitions
      exactly the owed steps (two DIFF→PASS, two BUILDFAIL→PASS); the baseline is
      re-baselined in place and the two stale inventory rows removed, leaving
      57 classified rows (0 fixable, 43 structural, 14 environmental). Iteration
      584 fixes the two-program `sp_unbox_i … not Int64` cluster the BUILDFAIL
      survey named: `cr_emit_block` no longer widens a block parameter when the
      receiver's analyzer type is a CONCRETE array kind (a stale pin), so
      `arr.sort_by { |x| … }` binds the element directly —
      `test_array_sort_by_schwartzian` **BUILDFAIL→PASS**, and
      `test_nil_narrowing_flag_window` (same fix) now BUILDS but diverges on
      array growth (`b[5] = 9`), a BUILDFAIL→DIFF step whose inventory row is
      ADDED at adoption. Manifest delta exactly those two programs; next
      adoption should read **1,516 PASS, DIFF 58**, BUILDFAIL **308**, REFUSED
      **7,276**. Iteration 585 then gives a top-level raise Ruby's backtrace
      frame: when the program reads `backtrace`, the prelude reopens `Exception`
      with an `sp_bt` property (`backtrace` falls back to `previous_def`) and the
      `raise Cls, msg` arm records `"<file>:<line>:in '<main>'"` for a raise in
      the top-level scope — `test_exception_backtrace_empty` **DIFF→PASS**, three
      changed programs re-run with 0 regressions, so the next adoption should
      read **1,517 PASS, DIFF 57** (removing that row, adding the 584 one),
      BUILDFAIL **308**, REFUSED **7,276**. Iteration 586 then renders Ruby's
      `#<Random:0x...>` for `Random#inspect`/`#to_s` (Crystal's PCG32 shows its
      own type and 66-character state): a pre-pass on the `Random` constant makes
      the prelude reopen `class Random::PCG32` (Random is a module) with the
      28-character Ruby form — `test_random_inspect` **DIFF→PASS**, three
      changed programs re-run with 0 regressions, so the next adoption should
      read **1,518 PASS, DIFF 56** (removing that row too), BUILDFAIL **308**,
      REFUSED **7,276**. Iteration 587 hashes a Float `Random` seed to an
      integer (`Random.new(1e300)` overflowed Crystal's seed conversion, and the
      test asks only for reproducibility and difference): the `Random.new` arm
      emits `Random.new((<arg>).hash)` for a Float argument —
      `test_random_float_seed` **DIFF→PASS**, manifest delta exactly one program,
      so the next adoption should read **1,519 PASS, DIFF 55** (removing that row
      as well), BUILDFAIL **308**, REFUSED **7,276**. Run `20261103-205854` (the
      driver's full run at the 587 HEAD) is then ADOPTED: **1,519 PASS / DIFF 55 /
      EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**, 0 regressions against the
      1,515 baseline, its five transitions exactly the owed steps of 584–587; the
      baseline is re-baselined in place (three inventory rows removed, the
      `test_nil_narrowing_flag_window` row added), leaving 55 classified rows
      (0 fixable, 44 structural, 11 environmental). Iteration 589 gives a Struct
      index miss CRuby's exact message (the generated `[]`/`[]=` wrote "bad
      index"/"no member"): `offset <key> too small|too large for struct(size:N)`
      and `no member '<key>' in struct`, the bound check split so each side names
      its own offset — `test_struct_index_dynamic` **DIFF→PASS**, 49-program
      manifest delta (every Struct-using program) re-run with 0 regressions, so
      the next adoption should read **1,520 PASS, DIFF 54** (removing that row),
      BUILDFAIL **307**, REFUSED **7,276**. Iteration 590 measured two dead ends
      and changed no source: (A) `value_leaves_logic`'s chain breaks in TWO
      places — a `TY_POLY_ARRAY` parameter is emitted UNANNOTATED (so Crystal
      monomorphizes it from call sites that still pass a concrete array) and its
      call site is a block parameter `widen_arg_array` refuses to follow;
      (B) a stored Enumerator's `with_index` value fix works for two of three
      lines, but the third needs a RE-ITERABLE enumerator (Crystal's `.each`
      iterator is single-use, the "drains the snapshot" model). Both reverted;
      counts unchanged at HEAD: **1,520 PASS / DIFF 54 / BUILDFAIL 307 /
      REFUSED 7,276**. Iteration 591 gives a seedless symbol fold Ruby's
      nil-on-empty answer: `sp_reduce_sym_opt` for a receiver that may be empty
      (a literal with elements keeps the non-nil `reduce`), the receiving
      parameter nilable only when its body nil-tests it, and a two-argument
      String slice under `nil_ok` (which an interpolation now sets) emitting
      `[]?` — `test_inject_symbol_root` **DIFF→PASS**, 21-program manifest delta
      re-run with 0 regressions, so the next adoption should read **1,521 PASS,
      DIFF 53** (removing that row and 589's), BUILDFAIL **307**, REFUSED
      **7,276**. Iteration 592 measured two more dead ends and changed no source:
      the statically-out-of-range rule must NOT be extended to a local with a
      literal length (`[]?` makes the read `T?`, and only a nil-tolerant USE can
      accept that — `nil_ok` is a call-site fact, not a static length; the change
      regressed four PASSes and two DIFFs), and widening a `TY_POLY_ARRAY`
      parameter's sources has no effect while the parameter is still emitted
      UNANNOTATED. The nil-FLOW-THROUGH-LOCALS fact is now the measured blocker of
      the whole `Index out of bounds` crash cluster. Counts unchanged: **1,521
      PASS / DIFF 53 / BUILDFAIL 307 / REFUSED 7,276**. Run `20261103-214926`
      (the driver's full run at the 591 HEAD) is then ADOPTED: **1,521 PASS /
      DIFF 53 / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**, 0 regressions
      against the 1,519 baseline, its two transitions exactly the owed rows
      (`test_struct_index_dynamic`, `test_inject_symbol_root`); the baseline is
      re-baselined in place and the two stale inventory rows removed, leaving 53
      classified rows (0 fixable, 43 structural, 10 environmental). Iteration 594
      measured the next rung's exact obstacle and changed no source: the nil-use
      machinery is already in place (`cr_maybe_missing` covers an ARRAY `[]` read,
      and the write arm declares `T?` when every read is nil-safe), but the tally
      prints `x reads=7 safe=6` — the `x` in `p x.size if x` is visited TWICE as
      unsafe, and `cr_mark_narrowed_reads` only bumps `safe`, so the second visit
      can never balance. Counts unchanged: **1,521 PASS / DIFF 53 / BUILDFAIL
      307 / REFUSED 7,276**. Iteration 595 gives `Dir.glob` its trailing-separator
      facts: a non-`**` directory pattern globs the base and keeps
      `File.directory?` entries (following symlinks) with the separator appended,
      and `**/` runs a recursive walk that lists but does not DESCEND a symlinked
      directory (Crystal's own trailing-slash glob raises `Unreachable`) —
      `test_dir_glob_slash_and_dedup` **DIFF→PASS**, 7-program manifest delta
      re-run with 0 regressions, so the next adoption should read **1,522 PASS,
      DIFF 52** (removing that row), BUILDFAIL **307**, REFUSED **7,276**.
      Iteration 596 then measured the nil-use tally's next obstacle and changed no
      source: the read `x` in `p x.size if x` sits in BOTH a REF and an array slot
      of its `CallNode` parent, so it is counted twice as unsafe (`x reads=7
      safe=6`), and deduping the visit makes the tally worse (`safe=3`) because
      the narrowed-region mark pairs with those visits. The tally needs to be
      keyed by READ NODE, not by name. Counts unchanged: **1,522 PASS / DIFF 52 /
      BUILDFAIL 307 / REFUSED 7,276**. Iteration 597 does exactly that:
      `NilUseTally` keeps a record per READ NODE (idempotent, with `nrec`
      saved/restored), so an `&.` receiver and an `if x` predicate are now
      correctly nil-safe, and a `miss_locals` set makes a REBIND of a `T?`-declared
      local emit its value nil-tolerantly — `test_array_literal_range_past_end`
      **DIFF→PASS**, 11-program manifest delta re-run with 0 regressions, so the
      next adoption should read **1,523 PASS, DIFF 51** (removing that row and
      595's), BUILDFAIL **307**, REFUSED **7,276**. Run `20261103-223716` (the
      driver's full run at the 597 HEAD) is then ADOPTED: **1,523 PASS / DIFF 51 /
      EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**, 0 regressions against the
      1,521 baseline, its two transitions exactly the owed rows
      (`test_dir_glob_slash_and_dedup`, `test_array_literal_range_past_end`); the
      baseline is re-baselined in place and the two stale inventory rows removed,
      leaving 51 classified rows (0 fixable, 42 structural, 9 environmental).
      Iteration 599 makes a read used as the KEY of a `[]=` on a WIDENED hash
      nil-safe (the pre-pass must key on the analyzer type `TY_POLY_POLY_HASH`,
      since the emitter's boxed-hash pin is registered at emission time) —
      `test_hash_nil_key_program_last_print` **DIFF→PASS**, manifest delta exactly
      one program, so the next adoption should read **1,524 PASS, DIFF 50**
      (removing that row), BUILDFAIL **307**, REFUSED **7,276**. Iteration 600
      measured the array-literal element flow and changed no source: a post-pass
      found the literal `[3, b]` and its iterator call, but
      `nt_ref(call, "block")` is -1 for this shape even though the emitted call
      carries the block (the analyzer's block lowering names it only on the
      emitted call), so a pre-pass keyed on the original call cannot see it.
      Iteration 601 found where the block really goes: the analyzer's iterator
      lowering replaces the source call with a block-bearing `each` whose receiver
      is a synthetic `recv` call, while the literal's parent is a blockless `[]`
      call, so the chain `literal -> [] -> recv -> each{}` is not walkable from
      either end in one hop. The durable fix is an analyzer node flag for the
      element-iterator binding. Iteration 602 walked one more hop: the lowered
      `each` takes a LOCAL READ named `recv`, and a post-pass following that
      local's single write (then its value's receiver, then the literal) compiled
      and did not fire — the synthetic write is not reachable through
      `cr_local_single_write_value`, so the analyzer flag is the only route left.
      Run `20261103-234328` (the driver's full run at the 599 HEAD) is then
      ADOPTED: **1,524 PASS / DIFF 50 / EXITDIFF 2 / BUILDFAIL 307 / REFUSED
      7,276**, 0 regressions against the 1,523 baseline, its single transition
      exactly the owed row (`test_hash_nil_key_program_last_print`); the baseline
      is re-baselined in place and the stale inventory row removed, leaving 50
      classified rows (0 fixable, 41 structural, 9 environmental). Iteration 604
      measured what is left of the `Index out of bounds` cluster and changed no
      source: every remaining member turns on the nil-EXTENSION WRITE (an array a
      store can grow must have `T?` elements and pad the gaps), plus a dynamic
      `+` for one program — not another tally gap (592 measured that a nilable
      read alone regresses six programs). Iteration 605 hand-patched the emitted
      program for `test_or_default_never_nil` and proved TWO pieces suffice (a
      nilable `a` read and an `Array(Int64?)` `@ram` with a grow-and-pad store);
      the emitter's existing nil-gap ivar model misses it because the
      initialize value `[0] * 4` is a CALL and `cr_gap_read_ok` has no arm for an
      element read consumed nil-tolerantly one level up. Iteration 606 finishes
      both: a `||`-right post-pass makes the first read nilable, and the gap-ivar
      model accepts `[x] * n`, emits `Array(T?).new(n) { x }` and reads the ivar
      element nil-tolerantly one level up (gated to ivars — the local form turned
      `test_user_eq_on_nil_slot` into a refusal) — `test_or_default_never_nil`
      **DIFF→PASS**, manifest delta exactly that program, so the next adoption
      should read **1,525 PASS, DIFF 49**, BUILDFAIL **307**, REFUSED **7,276**.
      Iteration 607 measured the local half and changed no source:
      `nested_while_shared_header`'s growth store is on a PARAMETER (the same
      caller-widening wall as `value_leaves_logic`), and a `cr_gap_read_ok` arm
      for nil-TEST reads (`a[i] == nil`) regenerates ZERO changed programs, so it
      is corpus-dead and was reverted. The three block-parameter rungs are one
      analyzer piece. Run `20261104-001804` (the driver's full run at the 606 HEAD)
      is then ADOPTED: **1,525 PASS / DIFF 49 / EXITDIFF 2 / BUILDFAIL 307 /
      REFUSED 7,276**, 0 regressions against the 1,524 baseline, its single
      transition exactly the owed row (`test_or_default_never_nil`); the baseline
      is re-baselined in place and the stale inventory row removed, leaving 49
      classified rows (0 fixable, 40 structural, 9 environmental). Iteration 609
      gives an ANCHORED regex literal PCRE2's `m`: Ruby's `^`/`$` are always line
      anchors (probed that Crystal's `/^/m` agrees and `\A` is unaffected), and
      the literal emission appends `m` only when the pattern uses one —
      `test_regexp_pike_capture_and_bol` **DIFF→PASS**, 8-program manifest delta
      re-run with 0 regressions, so the next adoption should read **1,526 PASS,
      DIFF 48** (removing that row), BUILDFAIL **307**, REFUSED **7,276**.
      Iteration 610 then gives `String#split` on a REGEXP separator CRuby's field
      rules through a gated `sp_regex_split` (default strips trailing empties, a
      negative limit keeps them, an empty subject is `[]`, `//` splits into
      characters) — `test_regexp_split_compat` **DIFF→PASS**, 6-program manifest
      delta re-run with 0 regressions, so the next adoption should read **1,527
      PASS, DIFF 47**, BUILDFAIL **307**, REFUSED **7,276**. Iteration 611 found
      why the element-iterator walk kept failing and changed no source: `recv` is
      the parameter of the `builtins/enumerator.rb` template (`__enumw_map(recv)`
      → `recv.each { }`), so the block-bearing `each` the emitter can see belongs
      to that TEMPLATE, not the user's call — the binding exists only in the
      analyzer, which must carry it. Iteration 612 found the link after all: the
      rewritten call `__enum_each_with_index__0` carries the RECEIVER as ARGUMENT 0
      with the block on the call, so a post-pass that marks the literal's element
      reads nil-safe when the block parameter is all-nil-safe closes
      `test_hash_nil_key_local_copy` **DIFF→PASS** (manifest delta exactly that
      program, 0 regressions) — next adoption **1,528 PASS, DIFF 46**.
      Iteration 613 adopted run `20261104-005506`: **1,528 PASS / DIFF 46 /
      BUILDFAIL 307 / REFUSED 7,276**, 0 regressions against the 1,525 baseline,
      its three transitions exactly the owed rows (609, 610, 612); the baseline
      is re-baselined in place and the three stale inventory rows removed,
      leaving 46 classified rows (0 fixable, 38 structural, 8 environmental).
      Iteration 614 fixes `String#[Integer]`'s one-past-end boundary: Ruby
      answers nil at `index == length` while the emitter's `s[i, 1]?` spelling
      answered `""`. A gated `sp_str_at_exact` takes Ruby's nil there and the
      emitter routes single-index String reads through it (18-program
      HASH-only manifest delta) — `test_string_index_multibyte_offsets`
      **DIFF→PASS** over a targeted 18-program run (15 PASS / 1 DIFF / 2
      BUILDFAIL against 14 / 2 / 2, 0 regressions), so the next adoption
      should read **1,529 PASS, DIFF 45** (removing that row).
      Iteration 615 materializes a blockless Integer-iterator `map`: Ruby's
      `map` is eager while Crystal's `Iterator#map` answers a lazy
      `MapIterator`, so a `map` over `n.times`/`a.upto(b)`/`b.downto(a)` (and
      the same through `.each`/`.with_index`) now appends `.to_a` —
      `test_times_chain_boxed_receiver` **DIFF→PASS** plus two
      **BUILDFAIL→PASS** (`test_each_cons_with_index_map_no_double_gets`,
      `test_struct_member_size_reader`) over a 4-program HASH-only manifest
      delta, 0 regressions, so the next adoption should read **1,532 PASS,
      DIFF 44, BUILDFAIL 305** (removing that row too).
      Iteration 616 translates `&method(:name)` in block-argument position: it
      emitted an EMPTY block before, so the method object was never invoked.
      `cr_method_block_arg_target()` recognises the shape and `cr_emit_block`
      emits a real block that calls the named method with the callee's yield
      values — `test_cmethod_yield_method_object_block` **DIFF→PASS** (1-program
      HASH-only manifest delta, 0 regressions), so the next adoption should read
      **1,533 PASS, DIFF 43** (removing that row).
      Iteration 617 wraps a safe-navigated self-returning iterator in `tap`:
      `v&.each_slice(2) { }` answers v in Ruby while Crystal's Array/Hash
      block form answers Nil, which made the four non-nil lines print nil. The
      wrap is skipped when the block can `break` (Ruby then answers the break
      value), tested with the depth-limited `cr_node_has_kind` after the
      unbounded `cr_subtree_has_kind` segfaulted on a safe-nav subtree.
      `test_safe_nav_arg_iterators` **DIFF→PASS** (1-program HASH-only manifest
      delta, 0 regressions), so the next adoption should read **1,534 PASS,
      DIFF 42** (removing that row).
      Iteration 618 adopted run `20261104-114614`: **1,534 PASS / DIFF 42 /
      BUILDFAIL 305 / REFUSED 7,276**, 0 regressions against the 1,528 baseline,
      its six transitions exactly iterations 614–617 (four DIFF→PASS, the two
      615 BUILDFAIL→PASS); the baseline is re-baselined in place and the four
      stale inventory rows removed, leaving 42 classified rows (0 fixable, 34
      structural, 8 environmental).
      Iteration 619 makes a safe-navigated blockless filter (`v&.select`,
      `reject`, `find_all`, `filter_map`) an Enumerator over the receiver's own
      elements, because Crystal's `Hash#select()` with no block answers an
      empty Hash; `x.class` on a nilable receiver also stopped asserting
      (`nil.class` is NilClass). `test_safe_nav_blockless_enumerator`
      **DIFF→PASS** over a 7-program HASH-only manifest delta (three PASSes and
      three BUILDFAILs unchanged, 0 regressions), so the next adoption should
      read **1,535 PASS, DIFF 41** (removing that row).
      Iteration 620 tests a POLY global for RUBY truthiness in `||`: its
      `SpGlob` slot is a boxed SpValue, and a boxed nil is truthy in Crystal,
      so `$c || (puts :fb; {})` answered nil instead of evaluating the
      fallback. `cr_or_needs_truthy` now also accepts `cr_recv_boxed_global`,
      emitting `sp_or(SpGlob.c) do … end` — `test_parentheses_hash_fallback`
      **DIFF→PASS** (1-program HASH-only manifest delta, 0 regressions), so the
      next adoption should read **1,536 PASS, DIFF 40** (removing that row).
      Iteration 621 makes equality nil-tolerant for a NESTED maybe-missing
      read: the equality arm avoided `.not_nil!` only on a plain local/ivar, so
      `"abc"[5] == "b"` asserted instead of answering false. The `cmp_nil`
      operands now emit with `nil_ok = 1` — `test_str_index_cmp_multibyte`
      **DIFF→PASS** over a 10-program manifest delta (8 PASSes and one
      BUILDFAIL unchanged, 0 regressions), so the next adoption should read
      **1,537 PASS, DIFF 39** (removing that row).
      Iteration 622 renders a method-tail class value with Ruby's name: a
      returned value is the caller's value, so `::Hash.new.class` (a method
      tail) and `def j = ::Integer` take the `SpClassName` spelling the array
      element/hash value rules already use; the `.class` half is gated to
      CONTAINER receivers because a user object's `.class` tail is a usable
      class value (an ungated version exposed two REFUSED programs as
      BUILDFAIL). `test_root_constant_shadowed_by_module` **DIFF→PASS**
      (1-program HASH-only manifest delta, 0 regressions), so the next
      adoption should read **1,538 PASS, DIFF 38** (removing that row).
      Iteration 623 adopted run `20261104-124609`: **1,538 PASS / DIFF 38 /
      BUILDFAIL 305 / REFUSED 7,276**, 0 regressions against the 1,534 baseline,
      its four transitions exactly iterations 619–622 (all DIFF→PASS); the
      baseline is re-baselined in place and the four stale inventory rows
      removed, leaving 38 classified rows (0 fixable, 31 structural, 7
      environmental).
      Iteration 624 gives `Array#dig` Ruby's answers through a gated `sp_dig`
      (a missing/nil step is nil; a non-diggable intermediate raises TypeError,
      where Crystal's Array#dig raises IndexError) — `test_issue_2983`
      **DIFF→PASS** plus two **BUILDFAIL→PASS**
      (`test_yield_receiver_builtin_dig`,
      `test_yield_receiver_builtin_hash_pair_enumerable`) over a 3-program
      HASH-only manifest delta, 0 regressions, so the next adoption should read
      **1,541 PASS, DIFF 37, BUILDFAIL 303**.
      Iteration 625 gives `Hash#uniq` on a poly receiver its pairs: the `uniq`
      arm's `sp_uniq_eql` only took an Array, so a `yield` with a Hash site
      beside an Array one failed to build at the Hash instantiation. A gated
      Hash overload materializes `[key, value]` pair Arrays and delegates to
      the Array helper — `test_yield_receiver_builtin_hash_pair_enumerable`
      **BUILDFAIL→PASS** over a 6-program manifest delta (3 PASSes and one
      BUILDFAIL unchanged, 0 regressions), so the next adoption should read
      **1,542 PASS, DIFF 37, BUILDFAIL 302**.
      Iteration 626 marks a local bound from a GETTER over a nilable ivar as
      nilable (guarded by "some read is not nil-safe"), so `m = hh.h` then
      `m["a"]` asserts at the receiver position and the index read keeps its
      nil-for-a-miss `[]?` — `test_str_str_hash_nullable_bracket_assign`
      **BUILDFAIL→PASS** over a 1-program HASH-only manifest delta, 0
      regressions, so the next adoption should read **1,543 PASS, DIFF 37,
      BUILDFAIL 301**.
      Iteration 627 spells a reopened builtin STRUCT as `struct`, not `class`:
      `Float` → `struct Float64`, `Symbol` → `struct Symbol` (beside the
      existing `Integer` → `struct Int`), because Crystal rejects
      `class Symbol` with "not a class, it's a struct" —
      `test_symbol_reopen_string_names` **BUILDFAIL→PASS** over a 2-program
      manifest delta (the other still BUILDFAIL one step later, 0
      regressions), so the next adoption should read **1,544 PASS, DIFF 37,
      BUILDFAIL 300**.
      Iteration 628 adopted run `20261104-135404`: **1,543 PASS / DIFF 37 /
      BUILDFAIL 301 / REFUSED 7,276** at the iteration-627 HEAD, 0 regressions
      against the 1,538 baseline; its five transitions are exactly iterations
      624–627 (one DIFF→PASS and four BUILDFAIL→PASS). The baseline is
      re-baselined in place and the stale inventory row removed, leaving 37
      classified rows (0 fixable, 31 structural, 6 environmental).
      Iteration 629 routes a poly/unknown receiver's
      `first`/`shift`/`flatten`/`slice`/`assoc`/`rassoc` through gated
      `sp_*_any` kind-dispatch helpers (a Hash's pair answers as `[k, v]`,
      `Hash#flatten` as the flat pair list, `Array#slice(i)` as the index read,
      the pair search) — `test_yield_receiver_builtin_more_array_hash_shared`
      **BUILDFAIL→PASS** over a 6-program manifest delta (2 PASSes and 3
      BUILDFAILs unchanged, 0 regressions), so the next adoption should read
      **1,544 PASS, DIFF 37, BUILDFAIL 300**.
      Iteration 630 reopens the mutable-String `SpStr` (gated on a
      `start_with?`/`end_with?` call) with the Ruby prefix/suffix predicates
      (any? over the candidates) and `delete(*others)` — the frozen-NUL
      program's `Array(SpStr)` reads now build and answer CRuby
      (`test_frozen_nul_literal_cache` **BUILDFAIL→PASS** over a 17-program
      manifest delta: 11 PASSes and 5 other BUILDFAILs unchanged, 0
      regressions), so the next adoption should read **1,545 PASS, DIFF 37,
      BUILDFAIL 299**.
      Iteration 631 gives `sum` on a poly/union receiver Ruby's Integer-0
      accumulator through a gated `sp_sum_any` (an empty Float array answers
      0, not Crystal's 0.0; a non-Array union arm raises NoMethodError) —
      `test_boxed_float_array_empty_sum` **BUILDFAIL→PASS** over a 13-program
      manifest delta (12 PASSes unchanged, 0 regressions), so the next adoption
      should read **1,546 PASS, DIFF 37, BUILDFAIL 298**.
      Iteration 632 adopted run `20261104-144734`: **1,546 PASS / DIFF 37 /
      BUILDFAIL 298 / REFUSED 7,276** at the iteration-631 HEAD, 0 regressions
      against the 1,543 baseline; its three transitions are exactly iterations
      629–631 (all BUILDFAIL→PASS). The baseline is re-baselined in place; the
      inventory was already clean at 37 rows (0 fixable, 31 structural, 6
      environmental).
      Iteration 633 measured and reverted two poly/union rungs (no source
      change): a `sp_cmp_any` min/max fold fixed
      `test_array_literal_minmax_splat`'s union comparison but the next seam is
      a destructured block parameter's union `.size`; teaching
      `cr_node_is_spvalue` a boxed-array element read fixed
      `test_hash_one_class_values_bounds`'s first call but the next is a
      helper-returned SpValue, and the broad form changed 46 programs with no
      PASS gain. The durable fix is the boxed-container model.
      Iteration 634 gives a maybe-Time union receiver (`b = [t, 1][0]`) its
      Time reads: `cr_expr_may_time`/`cr_expr_is_time_result` route
      round/floor/ceil through `sp_time_round_any` and ctime/asctime through
      `sp_time_ctime_any`, and the Time field arm accepts a Time-result
      receiver — `test_boxed_time_round_ctime` **BUILDFAIL→PASS** over a
      3-program manifest delta (2 PASSes hold, 0 regressions), so the next
      adoption should read **1,547 PASS, DIFF 37, BUILDFAIL 297**.
      Iteration 635 gives a poly/union receiver's `times` a block helper and
      `*` a kind dispatch (`sp_times_any`, `sp_mul_any`: numeric product,
      String/SpStr/Array repeat, else NoMethodError) —
      `test_poly_times_block_param_typed` **BUILDFAIL→PASS** over a 43-program
      manifest delta (27 PASSes and 15 BUILDFAILs unchanged, 0 regressions), so
      the next adoption should read **1,548 PASS, DIFF 37, BUILDFAIL 296**.
      Iteration 636 measured and reverted two union rungs (no source change): a
      gated `sp_split_any` fixed the union `split` but the next seam was the
      same union's `size`; extending `sp_len_any` to poly receivers made the
      target PASS but regressed nine baselined PASSes (a poly receiver may be a
      user object whose own `size` the helper cannot answer) and exposed seven
      REFUSED programs. The durable fix is the boxed dispatch model.
      Iteration 637 adopted run `20261104-155711`: **1,548 PASS / DIFF 37 /
      BUILDFAIL 296 / REFUSED 7,276** at the iteration-635 HEAD, 0 regressions
      against the 1,546 baseline; its two transitions are exactly iterations
      634–635 (both BUILDFAIL→PASS). The baseline is re-baselined in place; the
      inventory was already clean at 37 rows (0 fixable, 31 structural, 6
      environmental).
      Iteration 638 gives a union receiver's `zip` a helper and Ruby's padding:
      `sp_zip_any` (Array arm = padded `zip?`, else NoMethodError) and a
      statically-shorter literal operand selects `zip?` in the typed arm —
      `test_zip_many_operands` **BUILDFAIL→PASS** over a 3-program manifest
      delta (one PASS holds, one BUILDFAIL stays, 0 regressions), so the next
      adoption should read **1,549 PASS, DIFF 37, BUILDFAIL 295**.
      Iteration 639 special-cases `[].transpose`: the boxed empty literal made
      Crystal's `Enumerable.element_type` macro run on an `SpValue`; an empty
      array literal receiver now emits `([] of Int64)` —
      `test_issue_3223` **BUILDFAIL→PASS** (1-program HASH-only manifest delta,
      0 regressions), so the next adoption should read **1,550 PASS, DIFF 37,
      BUILDFAIL 294**.
      Iteration 640 gives a union receiver's `sub`/`gsub`/`tr`/`squeeze`/
      `delete_prefix` a helper (`sp_strx_any`, plain-String arguments only, so
      a user class's same-named method and a Regexp pattern keep their paths) —
      `test_poly_recv_str_transform_class_method` **BUILDFAIL→PASS** and
      `test_poly_recv_string_shortcut_beside_class_method` **REFUSED→PASS**
      over a 2-program manifest delta, 0 regressions, so the next adoption
      should read **1,552 PASS, DIFF 37, BUILDFAIL 293, REFUSED 7,275**.
      Iteration 641 gives a user `hash` reader Ruby's TypeError on nil and
      synthesizes `==` from a class's `eql?` (the key protocol Ruby's Hash
      uses) — `test_hash_reader_as_key` **BUILDFAIL→PASS** over a 2-program
      manifest delta (one PASS holds, 0 regressions), so the next adoption
      should read **1,553 PASS, DIFF 37, BUILDFAIL 292**.
      Iteration 642 adopted run `20261104-164942`: **1,553 PASS / DIFF 37 /
      BUILDFAIL 292 / REFUSED 7,275** at the iteration-641 HEAD, 0 regressions
      against the 1,548 baseline; its five transitions are exactly iterations
      638–641 (four BUILDFAIL→PASS and one REFUSED→PASS). The baseline is
      re-baselined in place; the inventory was already clean at 37 rows (0
      fixable, 31 structural, 6 environmental).
      Iteration 643 measured the reopened-builtin dispatch by hand-patching:
      skipping the colliding `Int#abs` + a site dispatch + an
      `Integer#magnitude` alias builds, but `-@` still fails because Crystal's
      unary minus on Int bypasses a reopened no-arg `-`. Three coordinated
      pieces are needed, so nothing was landed (no source change).
      Iteration 644 lands them together: literal-bodied `abs`/`itself`/`-@`/
      `magnitude` methods of a reopened Integer/Float are lifted to top-level
      helpers (an overload per builtin class plus Ruby's fallback) and their
      zero-argument calls route there, including the unary `-@` arm —
      `test_yield_receiver_builtin_reopened` **BUILDFAIL→PASS** (1-program
      HASH-only manifest delta, 0 regressions), so the next adoption should
      read **1,554 PASS, DIFF 37, BUILDFAIL 291**.
      Iteration 645 adds `IO#readpartial` through a gated helper (Ruby checks a
      negative length before any read or stream check, answers "" for 0,
      otherwise the available bytes; `IO::EOFError` at EOF) —
      `test_io_readpartial_negative_length` **BUILDFAIL→PASS** (1-program
      HASH-only manifest delta, 0 regressions), so the next adoption should
      read **1,555 PASS, DIFF 37, BUILDFAIL 290**.
      Iteration 646 measured the poly IO receiver (no source change): `putc`
      and the Slice-taking `write` need helpers and the nullable slot still
      needs a maybe-nil RETURN model, while broadening the static type gates
      REGRESSED two baselined PASSes (a poly receiver is not necessarily an
      IO). The durable form is a run-time `is_a?(IO)` dispatch; reverted.
      Iteration 647 adopted run `20261104-173625`: **1,555 PASS / DIFF 37 /
      BUILDFAIL 290 / REFUSED 7,275** at the iteration-646 HEAD, 0 regressions
      against the 1,553 baseline; its two transitions are exactly iterations
      644–645 (both BUILDFAIL→PASS). The baseline is re-baselined in place; the
      inventory was already clean at 37 rows (0 fixable, 31 structural, 6
      environmental).
      Iteration 648 marks a local bound from a user method whose tail may
      answer nil as nilable (the receiver read asserts), reusing the
      `nilable_locals` pin and `cr_local_write_may_nil` (now accepting a write
      node) — `test_poly_string_aref_regexp` **BUILDFAIL→PASS** over an
      81-program manifest delta (56 PASSes hold, 0 regressions), so the next
      adoption should read **1,556 PASS, DIFF 37, BUILDFAIL 289**.
      Iteration 649 measured and reverted a plain union user-method dispatch:
      testing `when Frag` and raising otherwise regressed two baselined PASSes
      because a plain union may hold a builtin whose own method is right
      (`Array#replace`). The dispatch needs the union's element kinds, or a
      narrow `is-an-io-element` predicate for the IO family.
      Iteration 650 lands that predicate: `cr_recv_is_io_elem` (an index read of
      an array literal of known IO streams or `TY_IO` elements) gates `putc`,
      `read` and `write`, with a gated `sp_io_putc` — the IO poly-handle
      program **BUILDFAIL→PASS** over a 2-program manifest delta (the other
      PASS holds, 0 regressions), so the next adoption should read **1,557
      PASS, DIFF 37, BUILDFAIL 288**.
      Iteration 651 finished the maybe-nil model for a direct CALL receiver:
      `cr_call_may_nil` runs in `cr_emit_recv` for a user-object receiver and
      appends `.not_nil!` (`s.set(x).name`, `parent.churn(arg)`), while the
      concat arm keeps the local-only predicate so evaluation order is not
      reordered — 2 **BUILDFAIL→PASS** over a 32-program manifest delta, 0
      regressions, so the next adoption should read **1,559 PASS, DIFF 37,
      BUILDFAIL 286**.
      Iteration 652 adopted run `20261104-183029`: **1,559 PASS / DIFF 37 /
      BUILDFAIL 286 / REFUSED 7,275** at the iteration-651 HEAD (`4cb537cb1`),
      0 regressions against the 1,555 baseline; its four transitions are exactly
      iterations 648, 650 and 651 (all BUILDFAIL→PASS). The baseline is
      re-baselined in place (four changed status rows, order and row count
      unchanged); the inventory was already clean at 37 rows (0 fixable, 31
      structural, 6 environmental).
      Iteration 653 lets a Regexp pattern reach the union String-transform
      dispatch: the `sp_strx_any` arm accepts a `TY_REGEX` argument in position
      0 for the two-argument `sub`/`gsub` form and the helper gains the
      matching `a : Regex` overloads (Crystal's `String#gsub(pattern, String)`
      expands the same backreferences; any non-String receiver raises Ruby's
      NoMethodError) — `test_poly_gsub_str_arm` **BUILDFAIL→PASS** and
      `test_poly_sub_regexp_user_method_name` **REFUSED→PASS** over an exactly
      4-program manifest delta (two baselined PASSes gained only the overloads
      and re-run PASS), 0 regressions, so the next adoption should read
      **1,561 PASS, DIFF 37, BUILDFAIL 285, REFUSED 7,274**.
      Iteration 654 fixes an emitter CRASH: fifteen programs (the `time`/`uri`/
      `date` packages' readers and a few reader pairs of their own) drove the
      pre-emission "is this a mutable String?" scan into unbounded mutual
      recursion (`cr_scan_is_spstr` ↔ `cr_scan_ivar_written_spstr`) and
      segfaulted instead of refusing. The scan now threads a depth and answers
      "not a mutable String" past `CR_SCAN_DEPTH` (16); the manifest is
      unchanged over all 9,159 programs, the 15 now refuse with a named first
      obstacle (zero stdout), and a 45-program targeted run reports 30 PASS / 15
      REFUSED, 0 regressions — no PASS count moves, so the next adoption should
      still read **1,561 PASS, DIFF 37, BUILDFAIL 285, REFUSED 7,274**.
      Iteration 655 answers IO#print/puts/close on a union receiver: a hash
      literal holding an IO beside another kind (`{ 3 => File.open(…), 4 => "s"
      }`) emits `Hash(Int64, File | String)`, which has no single Crystal
      `print`/`puts`/`close`. `cr_recv_is_io_hash_elem()` recognises the read
      (any number of bindings — the test re-binds `h` per block), and the three
      calls go through `sp_io_print_any` / `sp_io_puts_any` (an `IO` overload
      writes the stream binary-safely, a fallback repeats Kernel's own) and
      `sp_io_close_any` (NoMethodError for a non-IO, as Ruby) —
      `test_io_puts_print_binary` **BUILDFAIL→PASS**, manifest delta exactly that
      program, 0 regressions, so the next adoption should read **1,562 PASS,
      DIFF 37, BUILDFAIL 284, REFUSED 7,274**.
      Iteration 656 renders the first-class Enumerator value the way Ruby does:
      a blockless `[1, 2, 3].each` prints `#<Enumerator: [1, 2, 3]:each>` (the
      emitter's spelling is the SOURCE collection, so `p v` printed the
      collection), and a STORED enumerator's `with_index { }` answers the source
      receiver where Crystal's `Iterator#with_index` answers Nil
      (`cr_enum_value_src` walks the `each`-family chain over a literal source
      and through the `enum_self_result` / `enum_recv` desugar hops;
      `cr_emit_enum_label` renders the label through the `SpClassName` shim for
      `p`/`puts`/`print`; `cr_emit_with_index` drains and answers the source) —
      four **DIFF→PASS** with a manifest delta exactly those four programs, 0
      regressions, so the next adoption should read **1,566 PASS, DIFF 33,
      BUILDFAIL 284, REFUSED 7,274**.
      Iteration 657 answers Ruby's blockless `select`/`reject`/`find_all`/
      `filter` as the Enumerator it is: until a block is given it walks the
      receiver's own elements, and Crystal's blockless `each` iterator is
      exactly that value (`next`/`class`/`to_a` agree), so the call emits
      `<recv>.each` and the `.class` arm names Enumerator
      (`cr_blockless_enum_sel` / `cr_local_binds_blockless_enum_sel`) —
      `test_issue_3062` **BUILDFAIL→PASS**, manifest delta exactly that program,
      0 regressions, so the next adoption should read **1,567 PASS, DIFF 33,
      BUILDFAIL 283, REFUSED 7,274**.
      Iteration 658 fixes two per-argument gaps: the print helpers set
      `nil_ok`/`class_render` once for ALL `p`/`puts`/`print` arguments, so
      every argument after the first lost Ruby's nil-tolerant read
      (`p 0, h[:missing]` raised KeyError) — the flags are now set per ARGUMENT;
      and a program's 0-parameter `def hash` is emitted as `def hash()` where
      Crystal's Hash calls `hash(hasher)`, so it never ran — a program class now
      also emits `def hash(hasher); hasher.int(hash); end` (a reopened Crystal
      builtin and a Struct keep their own). Manifest delta 24 programs, all run:
      `test_hash_key_user_hash_only` **DIFF→PASS**,
      `test_cmethod_default_new_subclass` **REFUSED→PASS**, one recorded
      REFUSED→BUILDFAIL exposure, 0 PASS regressions, so the next adoption
      should read **1,569 PASS, DIFF 32, BUILDFAIL 284, REFUSED 7,272**.
      Iteration 659 turns that exposure into a PASS: a TOP-LEVEL qualified class
      declaration (`class Text::Comparable` whose `module Text` is declared
      elsewhere) was emitted after the module had closed, so the constant
      `Text::Text__Comparable` every use site spells did not exist — Pass 1 now
      wraps it in `module <enclosing emitted name>` … `end`, the same shape the
      nested path already used (manifest delta 3 programs, all run, 0
      regressions), so the next adoption should read **1,570 PASS, DIFF 32,
      BUILDFAIL 283, REFUSED 7,271**.
      Iteration 660 stops the synthesized nil-seed `initialize` from shadowing
      an INCLUDED module's constructor (`class Box; include Sized; end` with
      `Sized#initialize(n)` behind a class value `[Box].map { |c| c.new(3).n }`):
      `cr_class_include_init` walks the include/prepend sets
      (`experiments/2026-11-04-included-module-initialize.md`) —
      `test_dynamic_new_skips_modules` **BUILDFAIL→PASS**, manifest delta exactly
      that program, 0 regressions, so the next adoption should read **1,571
      PASS, DIFF 32, BUILDFAIL 282, REFUSED 7,271**.
      Iteration 661 adopted run `20261104-220316`: **1,571 PASS / DIFF 32 /
      EXITDIFF 2 / BUILDFAIL 282 / REFUSED 7,272**, its twelve transitions
      exactly iterations 653 and 655–660 (three REFUSED→PASS, five DIFF→PASS,
      four BUILDFAIL→PASS), 0 regressions, the baseline re-baselined in place
      (twelve rows) and the five PASS-flipped inventory rows removed (32 rows
      left: 26 structural, 6 environmental).
      Iteration 662 emits an INSTANCE copy beside a module's `module_function`
      method (`module_formatting`-style includes gave nothing: `undefined method
      'short_label' for Registry`) — `test_module_function_through_nested_include`
      **BUILDFAIL→PASS**, manifest delta 9 programs (all run, 0 regressions), so
      the next adoption should read **1,572 PASS, DIFF 32, BUILDFAIL 281,
      REFUSED 7,272**.
      Iteration 663 fixes a bare `filter` call: it was renamed to Crystal's
      `select`, where a BARE `select()` parses as Crystal's channel-`select`
      keyword (`unexpected token: "("`); the bare-call arm now emits
      `self.select(...)` when the enclosing class chain defines the Ruby name
      and the `filter`/`filter!` translation consults the enclosing chain
      (`recv < 0`) and the named class's singleton/instance chains for a class
      value — `test_inherited_cmethod_self_call_override` **BUILDFAIL→PASS**,
      manifest delta exactly that program, 0 regressions, so the next adoption
      should read **1,573 PASS, DIFF 32, BUILDFAIL 280, REFUSED 7,272**.
      Iteration 664 sends a `step` with a literal nil LIMIT through the LAZY
      helper (`sp_step2_i`), whose Int/Float overloads now answer the endless
      iterator — the eager Float overload called `limit.to_f` on the nil
      (`test_step_nil_limit_boxed_recv` **BUILDFAIL→PASS**, manifest delta 2
      programs both run, 0 regressions), so the next adoption should read
      **1,574 PASS, DIFF 32, BUILDFAIL 279, REFUSED 7,272**.
      Iteration 665 maps the `require "time"` class parsers
      `Time.iso8601`/`Time.xmlschema(str)` to `Time.parse_rfc3339` (the instance
      formats already worked) — `test_time_require_alone_stays_native`
      **BUILDFAIL→PASS**, manifest delta exactly that program, 0 regressions, so
      the next adoption should read **1,575 PASS, DIFF 32, BUILDFAIL 278,
      REFUSED 7,272**.
      Iteration 666 adopted run `20261104-225924`: **1,575 PASS / DIFF 32 /
      EXITDIFF 2 / BUILDFAIL 278 / REFUSED 7,272**, its four transitions exactly
      iterations 662–665 (all BUILDFAIL→PASS), 0 regressions, the baseline
      re-baselined in place (four rows); the DIFF inventory is clean at 32 rows
      (26 structural, 6 environmental).
      Iteration 667 routes a definite String's `byteslice` through Crystal's
      `byte_slice?` (the (start, count) pair and Range forms agree; the ONE-index
      form is Ruby 4.0's single byte, spelled `, 1`) — three **REFUSED→PASS**
      (`test_string_byteslice`, `test_poly_byteslice_range`,
      `test_source_encoding_binary_literal`) and one REFUSED→DIFF
      (`test_slice_length_overflow`, whose inventory row is owed at the next
      adoption; cause measured: `ARGV[0].to_i` with no argument), manifest delta
      4 programs, so the next adoption should read **1,578 PASS, DIFF 33 (1 row
      to add), BUILDFAIL 278, REFUSED 7,268**.
      Iteration 668 turns that exposure into a PASS: an `ARGV[i].to_i` read is
      emitted nil-tolerantly (`ARGV[i]?`) when the receiver is an ARGV element
      and `sp_to_i_arg` gains a `Nil` overload answering 0 — the target now
      agrees with live CRuby (its pinned `.expected` assumes a huge `n`, an
      ARGV-dependent oracle drift), manifest delta 52 programs (the shared
      helper block, all run, 0 regressions), so the next adoption should read
      **1,579 PASS, DIFF 32, BUILDFAIL 278, REFUSED 7,268**.
      Iteration 669 measured and REVERTED a render-propagation candidate for the
      non-render `.class` family (`p a.map { |x| x.class }`): it made the probe
      print `[Float]` like CRuby but its four-program manifest delta produced no
      gain and one REFUSED→BUILDFAIL exposure, so the tree stayed at HEAD; three
      further dead ends (compile-time `define_method` needs an analyzer scope,
      nil `<<` on a hash element needs nil-extension, and a raise for unknown
      poly names is unsound) are recorded. Counts unchanged.
      Iteration 670 measured three gates for a runtime-`case` String-transform
      dispatch on a poly/union receiver: poly/unknown/union (two PASS→DIFF
      regressions), union-or-poly-SpStr (the same regression) and union-only (no
      transition). All reverted; the durable fix is the emitted union's MEMBER
      LIST (one `case` arm per member), which no gate can substitute for.
      Iteration 671 adopted run `20261105-000407`: **1,579 PASS / DIFF 32 /
      EXITDIFF 2 / BUILDFAIL 278 / REFUSED 7,268**, its four transitions exactly
      iterations 667–668 (all REFUSED→PASS), 0 regressions, the baseline
      re-baselined in place (four rows); the DIFF inventory is clean at 32 rows.
      Iteration 672 asserts a maybe-nil user-method CALL at an ARITHMETIC operand
      (`cr_emit_operand_nn`'s last resort is `cr_call_may_nil`; comparisons keep
      the union) and teaches `cr_call_may_nil` that a `while`/`until` body TAIL
      answers nil — `test_while_tail_return_type` **BUILDFAIL→PASS**, manifest
      delta 44 programs (all run, 0 PASS regressions), so the next adoption
      should read **1,580 PASS, DIFF 32, BUILDFAIL 277, REFUSED 7,268**.
      Iteration 673 emits Ruby's element-by-element form for a SPLAT multiple
      assignment whose RHS is a non-literal Array value (the `__destr_*`
      destructured-parameter source among them): the rest was dropped because the
      splat arm required a literal RHS — `test_method_param_destructure`
      **BUILDFAIL→PASS**, plus one recorded REFUSED→BUILDFAIL exposure
      (`test_local_read_before_widen`), manifest delta 2 programs, 0 PASS
      regressions, so the next adoption should read **1,581 PASS, DIFF 32,
      BUILDFAIL 278, REFUSED 7,266**.
      Iteration 674 auto-splats a 2+-parameter block over a POLY receiver
      (`r.reject { |a, b| }` where `r` is an outer block parameter): the `splat`
      condition now covers POLY/UNKNOWN receivers for the element-yielding
      iterators — `test_issue_2930` **BUILDFAIL→PASS**, manifest delta 9 programs
      (all run, 0 PASS regressions), so the next adoption should read **1,582
      PASS, DIFF 32, BUILDFAIL 277, REFUSED 7,266**.
      Iteration 675 appends a trailing `nil` to a block whose TAIL contains a
      call typed VOID (a method every path of which raises) — Crystal cannot
      infer such a block's return type — while EXCLUDING rescue tails, which
      answer the rescue's value (two PASS regressions caught and restored):
      `test_raise_only_method_more_positions` **BUILDFAIL→PASS**, manifest delta
      12 programs (all run), so the next adoption should read **1,583 PASS,
      DIFF 32, BUILDFAIL 276, REFUSED 7,266**.
      Iteration 676 adopted run `20261105-005838`: **1,583 PASS / DIFF 32 /
      EXITDIFF 2 / BUILDFAIL 275 / REFUSED 7,267**, its five transitions exactly
      iterations 672–675 (four BUILDFAIL→PASS and 673's recorded exposure), 0
      regressions, the baseline re-baselined in place (five rows); the DIFF
      inventory is clean at 32 rows.
      Iteration 677 measured and REVERTED dropping `.lazy` on a step enumerator
      (Crystal's iterators are lazy and have no `lazy`; the next error is a
      union-block member mismatch), and verified `raise ArgumentError, "…"`
      already agrees with CRuby. Counts unchanged.
      Iteration 678 measured two candidates for the remaining `<<`-on-nil
      programs (a container-wide maybe-nil assert gate; a lazy-init assert on the
      getter's own tail read) and reverted both: the bare-call callee lookup does
      not cross the class chain and the boxed store does not see through a getter
      call. Counts unchanged.
      Iteration 679 binds `Array.new(n) { |i| … }`'s index as an Integer
      (`i = __spaiN.to_i64`): Crystal yields Int32 there, so element arithmetic
      stayed Int32 and an `Array(Array(Int64))` slot rejected it — three
      **BUILDFAIL→PASS** (`test_ivar_recv_before_call_arg`,
      `test_generator_element_cycle`, `test_reader_operands_pure_read`), manifest
      delta 13 programs (all run, 0 regressions), so the next adoption should
      read **1,586 PASS, DIFF 32, BUILDFAIL 272, REFUSED 7,267**.
      Iteration 680 makes a zero-argument `String#count` raise Ruby's
      ArgumentError (Crystal's own stdlib cannot compile that call); the corpus
      never exercises it (its sites are poly receivers) but the probe is
      byte-identical to CRuby. Counts unchanged.
      Iteration 681 adopted run `20261105-014357`: **1,586 PASS / DIFF 32 /
      EXITDIFF 2 / BUILDFAIL 272 / REFUSED 7,267**, its three transitions
      exactly iteration 679 (all BUILDFAIL→PASS), 0 regressions, the baseline
      re-baselined in place (three rows); the DIFF inventory is clean at 32 rows.
      Iteration 682 implemented and measured a call-site rewrite for
      `obj.method(:m).call(args)` (the corpus has 385 `.call` and 51 `&` sites):
      all 5 affected programs also use the bound value another way, so it gave
      zero gains and five downgrades (four REFUSED→BUILDFAIL, one REFUSED→DIFF) —
      reverted; `method(:m)` needs the VALUE model. Counts unchanged.
      Iteration 683 implemented `Enumerator#peek` (a by-value `it.next` helper) and
      a StopIteration class-name mapping for `test_issue_3229`, then reverted both:
      the name mapping sits in the UNCONDITIONAL prelude (a whole-corpus manifest
      delta) and `e.rewind` is the next seam, needing the stored enumerator's
      source. Counts unchanged.
      Iteration 684 emits `x.freeze` on an immutable String/Integer/Float/Symbol
      receiver as a no-op (the frozen bit is unobservable there; a mutable SpStr
      keeps the refusal) — two **REFUSED→PASS**
      (`test_frozen_string_global_survives_gc`, `test_string_dedup_frozen_self`),
      manifest delta exactly 2 programs, 0 regressions, so the next adoption
      should read **1,588 PASS, DIFF 32, BUILDFAIL 272, REFUSED 7,265**.
      Iteration 685 answers `"lit".frozen?` from the literal's own `fzl` flag
      (Prism records `# frozen_string_literal: true`), keeping the refusal for any
      computed/SpStr value; the corpus never asks a literal, so the delta is zero
      and the arm is kept as an exact answer. Counts unchanged.
      Iteration 686 translates a MULTI-argument `Array#append` to `push` (the
      one-argument forms keep their refusal after measuring five exposures):
      `test_array_push_multi_arg` **REFUSED→PASS**, manifest delta exactly that
      program, 0 regressions, so the next adoption should read **1,589 PASS,
      DIFF 32, BUILDFAIL 272, REFUSED 7,264**.
      Iteration 687 routes a `Hash#replace` whose single argument shares the
      receiver's K/V through `sp_hash_replace` (clear + refill, preserving the
      receiver's identity): `test_hash_replace_variants` and
      `test_hash_transform_keys_bang` **REFUSED→PASS**, one recorded
      REFUSED→BUILDFAIL exposure (`test_hash_block_valued_next`), manifest delta
      3 programs, 0 PASS regressions, so the next adoption should read **1,591
      PASS, DIFF 32, BUILDFAIL 273, REFUSED 7,261**.
      Iteration 688 implemented `Hash#flatten` (the pairs array with Crystal's
      one-level flatten chained per literal depth; probed against CRuby at depths
      0/1/2), then reverted it: the only program that reaches the arm needs
      `flatten(-1)` (unbounded), so the delta was one REFUSED→BUILDFAIL exposure
      and no gain. Counts unchanged.
      Iteration 689 translated the BLOCK form of `Hash#update` to `merge!` (the
      conflict block is |key, old, new| in both languages; the probe matched
      CRuby), then reverted it: all three affected programs are boxed/union merge
      blocks that then fail at `yield expected to be SpValue, not (Int64 |
      SpValue)` — three REFUSED→BUILDFAIL exposures, no gain. Counts unchanged.
      Iteration 690 adopted run `20261105-023427` (taken at the iteration-684
      HEAD): **1,588 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 272 / REFUSED
      7,265**, its two transitions exactly iteration 684's frozen gains, 0
      regressions, the baseline re-baselined in place (two rows); iterations 686
      and 687 are still to be confirmed, so HEAD expects **1,591 PASS, DIFF 32,
      BUILDFAIL 273, REFUSED 7,261**.
      Iteration 691 measured a call-site `case` dispatch for a poly `count` with
      the program's own `Object#count` (String arms raising Ruby's ArgumentError,
      Array/Hash → size): the else arm cannot name the method (Object's reopen is
      not a top-level def) and a receiver-typed call hits the same wall, so it was
      reverted — the shape needs `sp_box_send`. Counts unchanged.
      Iteration 692 makes `Hash#value?` an alias of `has_value?` (a pure name
      translation): `test_hash_value_p` **REFUSED→PASS** plus one recorded
      REFUSED→BUILDFAIL exposure (`test_splat_builtin_predicate_family`, then a
      two-argument `Hash#delete`), manifest delta 2 programs, so the next
      adoption should read **1,592 PASS, DIFF 32, BUILDFAIL 274, REFUSED
      7,259**.
      Iteration 693 tried Hash wrong-arity raises for a splatted `delete`/`[]`/
      `fetch`/`key?`: the first subset run showed ELEVEN PASS→DIFF regressions
      (`fetch(key, default)` legitimately takes two), so it was reverted
      immediately. The correction for the next attempt is a per-name arity table,
      not a blanket count. Counts unchanged.
      Iteration 694 implemented exactly that arity table: the eleven 693
      regressions are GONE (as predicted), but the target still stops at its next
      seam (a splatted String `limit` into `split`, which Ruby answers with a
      TypeError), so no gain and one exposure — reverted. The pair (arity table +
      split-limit TypeError) is now the frontier's first item. Counts unchanged.
      Iteration 695 adopted run `20261105-035440` (taken at the iteration-689
      HEAD): **1,591 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 273 / REFUSED
      7,261**, its four transitions exactly iterations 686–687, 0 regressions,
      the baseline re-baselined in place (four rows); iteration 692 landed after
      the run, so HEAD expects **1,592 PASS, DIFF 32, BUILDFAIL 274, REFUSED
      7,259**. Iteration 696 landed iteration 694's recorded PAIR: the per-name
      Hash arity table emits Ruby's `ArgumentError` for a splatted call count
      outside `[]`/`key?`/`has_key?`/`include?`/`member?`/`delete`/`key`/
      `value?`/`has_value?` (exactly 1) and `fetch` (1..2), and the
      splat-expanded `String#split` limit emits Ruby's `TypeError` for a
      String/mutable String/Symbol/nil limit (truncating a Float with
      `.to_i64`). Manifest delta exactly ONE program,
      `test_splat_builtin_predicate_family` REFUSED→PASS, byte-identical to
      CRuby, no new DIFF, so the next adoption should read **1,593 PASS, DIFF
      32, BUILDFAIL 274, REFUSED 7,258**.
      Iteration 697 adopted run `20261105-055305` (a driver delta run taken at
      the iteration-695 HEAD `910b7f96a`): **1,592 PASS / DIFF 32 / EXITDIFF 2 /
      BUILDFAIL 274 / REFUSED 7,259**, 0 regressions; its two delta programs are
      692's `test_hash_value_p` REFUSED→PASS and 694's exposure still BUILDFAIL.
      The baseline is re-baselined in place with that one row only (the splat row
      is left REFUSED because the run predates 696's fix), so HEAD reads **1,593
      PASS, DIFF 32, BUILDFAIL 273, REFUSED 7,259**. The
      BUILDFAIL survey over `20261105-035440` shows the largest cluster is 3
      (`Hash(…)#[]=` key kind), then 248 singletons dominated by `#[]=` key/value
      kinds and `Array(SpValue)` stores. Iteration 698 lands Ruby's Object#<=>
      rule for a pair of user objects whose class defines no `<=>`:
      `(recv == arg ? 0 : nil)` (static nil for different classes with no `==`),
      fixing `test_object_spaceship_default` BUILDFAIL→PASS with exactly one
      manifest row and no new DIFF, so HEAD should read **1,594 PASS, DIFF 32,
      BUILDFAIL 272, REFUSED 7,259**. (The `sort_by_bool_key` singleton is a
      different seam: Crystal's stdlib `sort_by!` needs a Comparable key.)
      Iteration 699 routes `sort_by!` with a block on an Array through
      `sp_sort_by_bang_any` (the stable `sp_sort_by_any` lowering plus an
      in-place `replace`), adds the Bool and two-nil arms to `sp_cmp_any` (with
      `sp_cmp_user` rendering true/false/nil on the right by inspect), and
      spells a value-position Bool-pair `<=>` as `(recv == arg ? 0 : nil)`.
      `test_sort_by_bool_key` BUILDFAIL→PASS; manifest delta 40 programs, a
      40-program targeted run 36 PASS / 4 BUILDFAIL with the target the only
      status change (0 regressions), so HEAD should read **1,595 PASS, DIFF 32,
      BUILDFAIL 271, REFUSED 7,259**. Measured residual: Crystal's `sort` calls
      the comparator in the opposite operand order from CRuby's on a two-element
      receiver, so an incomparable pair's error text names the operands reversed
      (recorded; no corpus program prints one through the new arms).
      Iteration 700 implements `Hash#flatten(depth)` as Ruby's
      `to_a.flatten(depth)`: the pairs array (Ruby `[k, v]` Arrays) plus one
      one-level `flat_map` spread per literal depth level (0 = the pairs) and
      Crystal's full `.flatten` for a negative depth; a non-literal depth is
      refused by name. `test_hash_flatten_depth` REFUSED→PASS with exactly one
      manifest row and no new DIFF, so HEAD should read **1,596 PASS, DIFF 32,
      BUILDFAIL 271, REFUSED 7,258**.
      Iteration 701 adopted the driver's FULL run `20261105-071355`, taken at
      that HEAD: **1,596 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 271 / REFUSED
      7,258**, 0 regressions against the 1,592 baseline; its four transitions
      are exactly iterations 696–700 (`test_splat_builtin_predicate_family`,
      `test_object_spaceship_default`, `test_sort_by_bool_key`,
      `test_hash_flatten_depth`), the baseline is re-baselined in place with
      those four rows, and HEAD now equals the adopted counts.
      Iteration 702 makes the ONE-argument `Array#append` follow `push`: the
      boxed-store arm's receiver-name map spells `append`→`push` and every
      push/`<<`/`unshift` name-keyed scan also accepts `append`, so a typed
      literal pushed a foreign value widens to the boxed carrier.
      `test_array_local_append_prepend_widen` REFUSED→PASS with one recorded
      REFUSED→BUILDFAIL exposure (`test_ptr_array_push_poly_value`, whose push
      form fails identically), so HEAD should read **1,597 PASS, DIFF 32,
      BUILDFAIL 272, REFUSED 7,256**.
      Iteration 703 lifts a FRESH non-empty typed array literal pushed a foreign
      element to the boxed carrier
      (`([sp_box(e0), …] of SpValue)`), because `sp_store_any` has no overload
      for `Array(Int64)` + String; `cr_lit_push_needs_lift` gates it on the
      element types, so same-type pushes are untouched.
      `test_bundle_int_a` BUILDFAIL→PASS with exactly one manifest row, no
      exposure, so HEAD should read **1,598 PASS, DIFF 32, BUILDFAIL 271,
      REFUSED 7,256**.
      Iteration 704 makes a splatted `dig` (`dig(*keys)`, `dig(a, *b, c)`) walk
      one collected key array (`sp_dig_keys(recv, [a, *(b), c])`) and, measured
      alongside, makes the `uses_dig` helper Ruby-faithful: the `to_int`
      protocol for Array indices (Integer/Float/`to_int`/nil/named-class
      TypeError) and NoMethodError for a receiver with no dig (only an
      INTERMEDIATE nil ends a dig). Four REFUSED→PASS
      (`array_dig_nested_index_conversion`, `boxed_dig_splat_keys`,
      `poly_recv_dig_splat`, `poly_value_dig_recv_hold`), manifest delta 8
      programs, targeted 8-program run all PASS with 0 regressions, so HEAD
      should read **1,602 PASS, DIFF 32, BUILDFAIL 271, REFUSED 7,252**.
      Iteration 705 emits a SUBJECTLESS `case` as an if/elsif chain testing each
      when condition for Ruby truthiness (literal folds, a splat condition via
      `any? { sp_truthy }`, else the new `sp_truthy` helper), because Crystal's
      `case nil when <cond>` compares with `===` and answers false for a true
      condition. `test_subjectless_when_truthiness` REFUSED→PASS with exactly
      one manifest row and no exposure (a container-push widening measured the
      same turn was reverted: +1 PASS but ten new BUILDFAILs), so HEAD should
      read **1,603 PASS, DIFF 32, BUILDFAIL 271, REFUSED 7,251**.
      Iteration 706 adopted the driver's delta run `20261105-094653`, taken at
      that HEAD: **1,603 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 271 / REFUSED
      7,251**, 0 regressions; its eight status changes are exactly iterations
      702–705 (seven gains plus `test_ptr_array_push_poly_value`
      BUILDFAIL→REFUSED), the baseline is re-baselined in place, and HEAD equals
      the adopted counts.
      Iteration 707 re-measured the frontier (no source change): the
      container-element widening is still blocked by ten DIFFERENT boxed-element
      seams (1 PASS for 10 exposures, reverted again); `test_string_*_overflow`
      is a deliberate oracle difference (CRuby 4.0.6 raises NoMemoryError); the
      Time-container / Dir / `+s` singletons each need a larger rung. The next
      bounded candidate is CONSTANT array widening from a pushed element
      (`test_const_path_array_push_widens`, the constant counterpart of
      iteration 703's fresh-literal lift).
      Iteration 708 lands it: `cr_const_push_widens` / `cr_const_hash_widens` /
      `cr_const_init_value` scan the program for stores on a constant by LEAF
      name and box a widened array literal, mark a widened hash literal with
      `cr_mark_hash_box`, and make `cr_recv_pin_kind` report the constant as the
      boxed carrier (falling through when neither matches, so the empty-literal
      constant pin is untouched). `test_const_path_array_push_widens`
      BUILDFAIL→PASS with exactly one manifest row and no new DIFF (a first
      version regressed two PASSes by short-circuiting that pin; the targeted
      subset caught it before landing), so HEAD should read **1,604 PASS, DIFF
      32, BUILDFAIL 270, REFUSED 7,251**.
      Iteration 709 makes the widening lift take MULTIPLE arguments:
      `cr_lit_push_needs_lift` checks every pushed argument (splats skipped) and
      both the store-path condition and the lift drop their `argc == 1` gate;
      `append` takes the route only on that widening shape.
      `test_array_push_lift_root` REFUSED→PASS with exactly one manifest row and
      no exposure (a fresh builtin-call receiver lift was measured and dropped:
      corpus-neutral, and it exposed `String#bytes`), so HEAD should read
      **1,605 PASS, DIFF 32, BUILDFAIL 270, REFUSED 7,250**.
      Iteration 710 measured the boxed-element dispatch rung and landed nothing:
      the `values()[i]` fix, `fetch`'s (already-unboxing) exception and the
      local-bound-from-boxed-read registration share one `cr_recv_boxed`
      decision, so separate patches re-open each other's paths; the measured
      patches and the single-predicate plan are recorded for the next attempt.
      Iteration 711 adopted the driver's delta run `20261105-110100`, taken at
      that HEAD: **1,605 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 270 / REFUSED
      7,250**, 0 regressions; its two transitions are exactly iterations
      708–709 (constant container widening, multi-argument push lift), the
      baseline is re-baselined in place, and HEAD equals the adopted counts.
      Iteration 712 lands the boxed-element dispatch pieces measured at 710:
      values/keys on a pinned boxed hash yield an array of SpValues, fetch
      yields the stored SpValue, and a POLY-typed local bound from such a read
      joins `poly_elems` (mutable Strings excluded — dispatching SpStr handles
      regressed two PASSes and the targeted subset caught it).
      `test_hash_one_class_values_bounds` BUILDFAIL→PASS; manifest delta 3
      programs, targeted run clean, so HEAD should read **1,606 PASS, DIFF 32,
      BUILDFAIL 269, REFUSED 7,250**.
      Iteration 713 boxes a widening hash argument that arrives as a METHOD's
      answer (`st((lg(:b); mkhash))`): the scan follows a zero-argument bare call
      whose callee tail is a hash literal and marks that literal.
      `test_hash_arg_through_sequence` BUILDFAIL→PASS with exactly one manifest
      row and no new DIFF, so HEAD should read **1,607 PASS, DIFF 32, BUILDFAIL
      268, REFUSED 7,250**.
      Iteration 714 re-measured the `Hash#[]=` cluster (no source change): the
      mutable-value scan's container-op exclusion is correct but corpus-neutral,
      and a hash-literal widening from a foreign `[]=` store buys no PASS and
      turns three programs into DIFFs because the stored value needs mutable-
      String IDENTITY (an SpStr handle shared through the hash). The
      mutable-String VALUE model is therefore the cluster's real prerequisite.
      Iteration 715 widens a brand-new array a builtin call just built when a
      pushed argument is foreign (`(<call>).map { sp_box }`, with
      `String#bytes`'s UInt8→Integer arm and multi-argument stores); iteration
      709's version had required no call arguments and one pushed argument.
      `test_push_onto_fresh_typed_array` REFUSED→PASS with 2 manifest rows (the
      other a neutral re-emission), so HEAD should read **1,608 PASS, DIFF 32,
      BUILDFAIL 268, REFUSED 7,249**.
      Iteration 716 adopted the driver's delta run `20261105-120946`, taken at
      that HEAD: **1,608 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 268 / REFUSED
      7,249**, 0 regressions; its three transitions are exactly iterations
      712, 713 and 715 (all gains), the baseline is re-baselined in place, and
      HEAD equals the adopted counts.
      Iteration 717 converts a POSITIONAL keyword-argument hash to its
      Symbol-keyed Hash literal only for a `merge`/`update`/`merge!` on a Hash
      receiver (the general emission was measured: 1 PASS for ~40 exposures and
      refused). `test_hash_dispatch_missing_cells` and
      `test_sym_int_hash_merge` REFUSED→PASS with two recorded
      REFUSED→BUILDFAIL exposures, manifest delta 4, no new DIFF, so HEAD
      should read **1,610 PASS, DIFF 32, BUILDFAIL 270, REFUSED 7,245**.
      Iteration 718 measured the follow-ups (no source change): the boxed merge
      argument fixes `polypoly`'s merge seam but its next seam is
      `Hash#assoc` on a boxed hash (no Crystal form; `sp_assoc_any` is
      Array-only), so the two belong to one rung; the merge-with-block form
      needs the parked `sp_hash_merge_any` model; `Hash.new(default)` needs
      key-kind back-propagation from reads; and the File/`gsub`/`spawn`
      keyword-hash shapes each have a further unrelated seam.
      Iteration 719 routes `Array#assoc`/`#rassoc` through the existing
      `sp_assoc_any`/`sp_rassoc_any` pair search (the refusal was stale: the
      helper is Ruby's rule for concrete arrays too), retiring the rejection
      gate's pin and adding an `expect_agree` ledger case.
      `test_array_assoc_rassoc`, `test_poly_array_assoc` and
      `test_typed_array_assoc_nil` REFUSED→PASS with one recorded exposure
      (`test_splat_typed_scalar_into_builtin`), so HEAD should read **1,613
      PASS, DIFF 32, BUILDFAIL 271, REFUSED 7,241**.
      Iteration 720 teaches the array-literal splat the Ruby rules: a definite
      non-nil scalar source is the one-element literal, a poly/unknown or
      nilable source goes through the gated `sp_splat_list` runtime dispatch
      (Array → itself, Nil → nothing, other → itself), and an array source keeps
      Crystal's `*`. `test_splat_poly_in_array_literal` BUILDFAIL→PASS with the
      719 exposure still at its next seam, so HEAD should read **1,614 PASS,
      DIFF 32, BUILDFAIL 271, REFUSED 7,240**.
      Iteration 721 adopted the driver's delta run `20261105-131626`, taken at
      that HEAD: **1,614 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 270 / REFUSED
      7,241**, 0 regressions; its nine transitions are exactly iterations
      717–720 (six REFUSED→PASS, one BUILDFAIL→PASS, three recorded
      REFUSED→BUILDFAIL exposures), the baseline is re-baselined in place, and
      HEAD equals the adopted counts.
      Iteration 722 emits `include A::B` with its FULL constant path (the leaf
      was ambiguous, but the path names exactly the module the analyzer
      resolved). `test_include_constant_path` and
      `test_reader_over_inherited_def_same_leaf` REFUSED→PASS with one recorded
      exposure (`test_compact_class_path_namespace`, the naming model), so HEAD
      should read **1,616 PASS, DIFF 32, BUILDFAIL 271, REFUSED 7,238**.
      Iteration 723 folds a statically decided `==`/`!=` between a pure
      container literal's `.size`/`.length` and an integer, so the dead arms of
      a statically empty splat expansion are not emitted (Prism spells the
      comparison `length`; that was why the 722 attempt missed).
      `test_splat_typed_scalar_into_builtin` BUILDFAIL→PASS with exactly one
      manifest row and no new DIFF, so HEAD should read **1,617 PASS, DIFF 32,
      BUILDFAIL 270, REFUSED 7,238**.
      Iteration 724 routes a splatted `dig` on a PLAIN (non-boxed) Hash receiver
      through the same helper (Crystal's `Hash#dig` cannot take a spread),
      giving five gains (`test_array_dig_splat_trailing_keys`,
      `test_dig_splat_receiver_order`, `test_dig_with_splat_keys`,
      `test_hash_dig_into_array` plus one re-emission) with one recorded
      exposure, so HEAD should read **1,622 PASS, DIFF 32, BUILDFAIL 270,
      REFUSED 7,233**.
      Iteration 725 reads a struct `dig` member named by a literal symbol
      through its getter (the concrete member type) and walks a run-time member
      name through `sp_dig_step`, which also unboxes an SpValue/SpBox
      intermediate; `test_dig_recv_hold_rest` REFUSED→PASS with a 17-program
      shared-helper manifest delta and no regression, so HEAD should read
      **1,623 PASS, DIFF 32, BUILDFAIL 269, REFUSED 7,233**.
      Iteration 726 adopted the driver's delta run `20261105-142040`, taken at
      the iteration-724 HEAD: **1,622 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL
      269 / REFUSED 7,234**, 0 regressions; its nine transitions are exactly
      iterations 722–724, the baseline is re-baselined in place, and HEAD
      expects **1,623 PASS** (725 landed after the run).
      Iteration 727 measured the mixed-write local unbox
      (`it = Item.new(0); it = h[k]; it.n`): the registration must be scanned at
      the TOP of the write arm because the boxed-read write takes an earlier
      returning branch; the patch is recorded, none landed (tree at HEAD).
      Iteration 728 lands the working form: the analyzer types such a local POLY
      and `CR_POLY_LOCALS` is 0, so every DIRECT write is boxed
      (`sp_box(value)`) and the local joins `poly_elems`/`box_write_locals`,
      making the slot one SpValue on both paths.
      `test_hash_one_class_value_unbox` BUILDFAIL→PASS with exactly one manifest
      row, so HEAD should read **1,624 PASS, DIFF 32, BUILDFAIL 268, REFUSED
      7,233**.
      The
      previous adoptions were 1,090 from
      `20261029-014342`
      (iteration 223), 1,083 from `20261029-001644`
      (iteration 218), 1,077 from `20261028-223623` (iteration 213) and 1,047
      from `20261028-174235` (iteration 206). History: 969 adopted from run `20261027-184129` (16th loop-owned re-baseline; 0 real regressions: four
      build timeouts were re-run PASS). Iteration 159 measured **+16 PASS**
      (985 expected, 0 PASS regressions) from the Kernel#Integer/#Float and
      `to_i(base)` rung, and iteration 160 a further **+2 PASS** (987 expected)
      from the boxed array element store, and iteration 161 a further **+1 PASS**
      (988 expected) from the boxed `SpStr` append plus `Array#insert`, and
      iteration 166 a further **+6 PASS** (994 expected) from `Array#pack` /
      `String#unpack1` and the Ruby error-class names, and iteration 171 a
      further **+5 PASS** (999 expected) from `catch`/`throw`, and iteration 172
      a further **+6 PASS** (1005 expected) from `equal?`, and iteration 173 a
      further **+1 PASS** (1006 expected) from the container-method cluster; run
      `20261028-083539` then re-baselined **1,012**, and iteration 175's M3 tail
      work (two named refusals plus an arm reverted for a hidden DIFF) puts HEAD
      at **1,013 expected**, and iteration 176 a further **+1 PASS** (1,014
      expected) from sorting a poly array through Ruby's comparator, and
      iteration 177 a further **+1 PASS** (1,015 expected) from folding `<=>`
      across non-comparable scalar kinds to Ruby's nil, and iteration 178 a
      further **+1 PASS** (1,016 expected) from lowering `sort_by` to Ruby's
      stable Schwartzian, and iteration 179 a further **+2 PASS** (1,018
      expected) from numbering backreferences (`\k<1>`/`\k<-1>`), and iteration 180
      a further **+2 PASS** (1,020 expected) from `SpStr#equal?` identity, and
      iteration 181 a BUILDFAIL→REFUSED conversion for typed-hash stores of a
      foreign kind, iteration 184 a further **+8 PASS** (1,028 expected) from
      `eql?`, iteration 185 a further **+5 PASS** (1,033 expected) from
      `then`/`yield_self`, iteration 187 a further **+1 PASS** (1,034 expected)
      from `String#slice`, iteration 189 a further **+3 PASS** (1,037 expected)
      from `Hash#key?`, iteration 192 a further **+2 PASS** (1,039 expected) from
      `Array#slice!`, and iteration 193 a further **+2 PASS** (1,041 expected)
      from `String#slice!`, and iteration 195 a further **+1 PASS** (1,040
      expected) from SpStr reads and widened-hash `dig`/`values_at`, and
      iteration 208 a further **+3 PASS** (1,056 expected) from
      `String#chomp`/`#ord`/`#chop`, and iteration 209 a further **+3 PASS**
      (1,059 expected) from the `collect`/`collect!` aliases, iteration 210
      a further **+3 PASS** (1,062 expected) from `!~`, iteration 211 a
      further **+6 PASS** (1,068 expected, DIFF 70) from `kind_of?`/`fail`/
      `one?` and the `is_a?` constant folds (which also turns the
      `test_poly_is_a` DIFF into a PASS, so 70 DIFFs remain), and iteration 212
      a further **+3 PASS** (1,071 expected) from emitting non-UTF-8 string
      literals as valid Crystal plus `scrub`/`Hash#to_h`/`Array#prepend`;
      run `20261028-223623` then re-baselined **1,077 PASS** (0 regressions,
      DIFF 70; 38 REFUSED→BUILDFAIL conversions, so BUILDFAIL 358), and
      iteration 214 a further **+3 PASS** (1,080 expected) from mapping
      `$stdout`/`$stderr`/`$stdin` to Crystal's IO constants, and iteration 215
      a further **+2 PASS** (1,082 expected) from the IO method surface
      (`write` coercion/multi-arg, `fileno`, `sync`/`sync=`, an `eof?`
      refusal), and iteration 216 a further **+1 PASS** (1,083 expected) from
      `nil.to_h`/`nil.to_a`, and run `20261029-001644` then re-baselined
      **1,083 PASS** (0 regressions, DIFF 70, BUILDFAIL 349), and iteration 220
      a further **+2 PASS** (1,085 expected) from `String#swapcase` and
      `delete_prefix`/`delete_suffix`, iteration 221 a further **+3 PASS**
      (1,088 expected) from `Object#object_id`, and iteration 222 a further
      **+2 PASS** (1,090 expected) from `String#oct`, and run `20261029-014342`
      then re-baselined **1,090 PASS** (0 regressions, DIFF 70, BUILDFAIL 349),
      and iteration 224 a further **+2 PASS** (1,092 expected) from
      `String#partition`/`#rpartition`, iteration 225 a further **+2 PASS**
      (1,094 expected) from `between?` and `Symbol#clamp`, and iteration 226 a
      further **+1 PASS** (1,095 expected) from the Struct rendering and
      `Struct#display`, and iteration 227 a further **+3 PASS** (1,098 expected)
      from `Enumerable#chunk` materialized with `.to_a`, and iteration 229 a
      further **+1 PASS** (1,099 expected) from `Array#delete_at` and the
      no-value `Array#insert`, iteration 231 converts the `end[...]` trap
      (4 BUILDFAIL→REFUSED) and iteration 232 the widened-hash merge (3 more,
      no PASS change). The
      remaining PASSes come from the M3 frontier: the remaining DIFFs are mostly
      structural, and the residual refusals cluster around representation rungs
      (Proc/lambda, Method and class objects, Rational/Complex, poly dispatch,
      nilable ivars, boxed array/hash stores) and the `pack`/`unpack` surface.
      Iteration 729 lands the naming model for a collision-renamed class: the
      declaration and every type/constant reference now spell Ruby's path
      (`WebPush::Connections`) rather than the doubled emitted nesting, with
      absolute `::` for an include/superclass inside a namespace, the resolved
      Ruby name for a rescue operand, and the compact-path parent taken from
      the Ruby path when the lexical link points at a superclass ancestor.
      `test_compact_class_path_namespace` BUILDFAIL→PASS and
      `test_nested_bundled_name_lexical` REFUSED→PASS over a 52-program
      manifest delta (0 PASS regressions, 0 new DIFF), so the next adoption
      should read **1,626 PASS, DIFF 32**, BUILDFAIL **267**, REFUSED **7,232**.
      Iteration 730 lands Hash#assoc/#rassoc on a Hash (`sp_assoc_eql`, the
      boxed-hash key comparison), boxes a `KeywordHashNode` merged into a
      default-proc hash, and translates the narrow `loc = HASH.to_proc` shape
      (`loc.call(k)` and `&loc` only) through `sp_hash_proc_call`:
      `test_polypoly_hash_assoc_to_proc` BUILDFAIL→PASS plus
      `test_hash_flatten_rassoc_compact` and `test_int_hash_nil_or_boxed_key`
      REFUSED→PASS over a 5-program manifest delta (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,629 PASS, DIFF 32**,
      BUILDFAIL **266**, REFUSED **7,230**.
      Iteration 731 emits the delegating `to_s(io)`/`inspect(io)` IO forms for
      a CLASS's own `self.to_s`/`self.inspect` (as it already did for instance
      methods) and restores Ruby's Module#inspect name when only `self.to_s` is
      overridden: `test_class_own_to_s_inspect_display` DIFF→PASS over a
      2-program manifest delta (0 PASS regressions, 0 new DIFF), so the next
      adoption should read **1,630 PASS, DIFF 31**, BUILDFAIL **266**, REFUSED
      **7,230** (the stale `display` inventory row drops there).
      Iteration 732 routes a one-argument Hash#merge with a conflict block
      through the gated `sp_hash_merge_any` when the receiver/argument value
      kinds disagree or the block answers a third kind (the result is the boxed
      Hash(SpValue, SpValue), the block still called on typed values; same-kind
      merges keep Crystal's native form):
      `test_hash_merge_block_value_widens_user_merge` BUILDFAIL→PASS over a
      one-program manifest delta (0 PASS regressions, 0 new DIFF), so the next
      adoption should read **1,631 PASS, DIFF 31**, BUILDFAIL **265**, REFUSED
      **7,230**.
      Iteration 733 opens the mutable-String VALUE model with its cheapest
      slice: `cr_scan_is_spstr_d` now answers through a parenthesised
      sequence's last statement and through a binding's assigned value, so
      `pair(x = +"l")` widens the callee's parameter to `String | SpStr`:
      `test_paren_call_fresh_string_value` and `test_strbuf_write_as_arg`
      BUILDFAIL→PASS plus `test_string_inline_yield_sequence_tail`
      REFUSED→PASS over a 3-program manifest delta (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,634 PASS, DIFF 31**,
      BUILDFAIL **263**, REFUSED **7,229**.
      Iteration 734 narrows `cr_hash_values_mutated` to a mutator call whose
      RECEIVER is the block's value parameter (a `[]=`/`[]` on another
      receiver no longer marks the hash's values mutable-String, which had
      emitted a boxed literal beside a plain target hash). Manifest delta 7
      programs, 6 PASS held and 1 BUILDFAIL held — no status move, no
      regression, no new DIFF; the recorded next seams are the ivar
      `Hash(String, String)` storing a `String | SpStr` parameter and the union
      `[]`/`[]=` on an object-or-int receiver. Counts stay **1,634 PASS /
      DIFF 31**, BUILDFAIL **263**, REFUSED **7,229**.
      Iteration 735 gives a blockless `RANGE.each` stored in a local read only
      through `next`/`peek`/`rewind` Ruby's external-iteration surface: a
      runtime `SpIterRange` holds the RANGE, converts `Iterator::Stop` into
      `StopIteration`, buffers `peek` and re-creates the iterator on `rewind`
      (an endless range cannot be materialized): `test_issue_3229`
      BUILDFAIL→PASS over a one-program manifest delta (0 PASS regressions, 0
      new DIFF), so the next adoption should read **1,635 PASS, DIFF 31**,
      BUILDFAIL **262**, REFUSED **7,229**.
      Iteration 736 spells a concrete hash `dup`'d into a slot the analyzer
      widened to `str_poly_hash` as the partially boxed
      `sp_str_hash_to_poly((expr).dup)` (a copy), with a more specific
      `sp_hash_store_any(Hash(String, SpValue), …)` overload, both gated:
      `test_str_poly_hash_dup_widen` and `test_str_poly_hash_dup_widen_from_int`
      BUILDFAIL→PASS over a 2-program manifest delta (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,637 PASS, DIFF 31**,
      BUILDFAIL **260**, REFUSED **7,229**.
      Iteration 737 admits a user-object element to the fresh mixed-literal
      constant-index cast (`[Obj.new, 1][0].as(Obj)`), closing the recorded
      object-or-int union bracket seam at the receiver's creation:
      `test_hash_each_store_beside_appending_aset` BUILDFAIL→PASS over a
      15-program manifest delta (6 PASS held, 9 BUILDFAIL held, 0 PASS
      regressions, 0 new DIFF), so the next adoption should read **1,638 PASS,
      DIFF 31**, BUILDFAIL **259**, REFUSED **7,229**.
      Iteration 738 lets the `cr_scan_spstr_params` call-site marking loop
      actually reach its documented fixpoint (its `pass < 1` bound meant a
      forwarding parameter was never marked): `test_handle_shape_r14_poly_in_method`
      BUILDFAIL→PASS and `test_string_identity_return_param` REFUSED→PASS over a
      2-program manifest delta (0 PASS regressions, 0 new DIFF), so the next
      adoption should read **1,640 PASS, DIFF 31**, BUILDFAIL **258**, REFUSED
      **7,228**.
      Iteration 739 keeps an SpStr-returning user method's handle through a
      RECEIVER call: `cr_value_is_spstr` answers through a parenthesised
      sequence's last statement and consults `spstr_returns` for
      `px.pick(s)` (resolved callee, else every same-name scope), so
      `outs << px.pick(s) << …` widens `outs` to `Array(SpStr)`.
      `test_handle_shape_r12/r18/r20`, `test_share_strings_prepend_override`
      and `test_string_array_append_value` gain PASS over a 10-program
      manifest delta with 0 PASS regressions and 0 new DIFF (two recorded
      REFUSED→BUILDFAIL exposures), so the next adoption should read
      **1,645 PASS, DIFF 31**, BUILDFAIL **260**, REFUSED **7,221**.
      Iteration 740 keeps mutable-String handles raw in a boxed array:
      `cr_recv_pin_kind` recognises one-argument `Array.new` as the boxed
      carrier, `sp_box(v : SpStr)` is `SpValue.new(v)` (Raw already includes
      SpStr), and a boxed-array store goes through `cr_emit_boxed`,
      which spells `String#dup`/`#clone` as `SpStr.new(recv)`:
      `test_paren_string_store_element_handle` REFUSED→PASS over a 22-program
      manifest delta (all 22 re-ran PASS; 0 PASS regressions, 0 new DIFF), so
      the next adoption should read **1,646 PASS, DIFF 31**, BUILDFAIL **260**,
      REFUSED **7,220**.
      Iteration 741 adds Ruby's two-argument slice on a mutable String
      (`sp_mut_slice`, gated): `test_handle_shape_r11_poly_mutate_alloc_arg`
      REFUSED→PASS over a one-program manifest delta (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,647 PASS, DIFF 31**,
      BUILDFAIL **260**, REFUSED **7,219**.
      Iteration 742 applies the statement arm's `.to_i64` conversion for an
      Int64 ivar fed a zero-argument size/length/bytesize to the VALUE-position
      ivar write too (`def initialize(s) = (@n = s.size)`): manifest delta 3
      programs, no status change, no regression. The frontier's
      `share_stub` prototype (base stub → override SpStr, base/override setter
      widening) was measured and REVERTED: it produced a BUILDFAIL→CRASH
      because Crystal bound the un-widened override, so that item waits on the
      class-value / virtual-dispatch rung. Counts stay **1,647 PASS / DIFF 31**,
      BUILDFAIL **260**, REFUSED **7,219**.
      Iteration 743 measured and REVERTED the class-value `raise` prototype:
      a per-class metaclass if-chain plus a rescue-variable `is_a?` dispatch
      moved 23 programs and regressed 7 baselined PASSes (the builtin exception
      arms already answer `message`/`to_s`/`inspect`/`backtrace`), so no source
      change. The unblock is one class-VALUE rung (`SpClassName#new`/
      `set_backtrace`, runtime `.new` over a class-value array, and a
      rescue-variable dispatch that defers to every builtin-exception arm).
      Counts stay **1,647 PASS / DIFF 31**, BUILDFAIL **260**, REFUSED **7,219**.
      Iteration 744 folds `respond_to?(:name)` on a CONCRETE user object from
      the method table (`cr_class_answers_method`: instance defs, readers,
      writers, Struct members), leaving a program-defined override and
      poly/class/builtin receivers on the existing path:
      `test_class_eval_string_static`,
      `test_class_header_alias_between_headers` and
      `test_class_header_alias_chain` REFUSED→PASS over a 7-program manifest
      delta, with 4 recorded REFUSED→BUILDFAIL exposures (0 PASS regressions,
      0 new DIFF), so the next adoption should read **1,650 PASS, DIFF 31**,
      BUILDFAIL **264**, REFUSED **7,212**.
      Iteration 745 closes the first exposure: a fresh non-empty literal whose
      element type cannot hold an `unshift`/`prepend` argument becomes the
      boxed carrier with a native `unshift(<boxed args>)`, and the
      `respond_to?` fold answers Comparable's surface (`<`/`<=`/`>`/`>=`/`==`/
      `between?`/`clamp`) when the class defines `<=>` and its body includes
      Comparable: `test_array_empty_and_pattern` REFUSED→PASS over a 2-program
      manifest delta (0 PASS regressions, 0 new DIFF), so the next adoption
      should read **1,651 PASS, DIFF 31**, BUILDFAIL **264**, REFUSED
      **7,211**.
      Iteration 746 fixes a constant path the analyzer resolved to a class
      outside its written parent (`module M; A = Foo; end; M::A` emitted
      `M::Foo`): when the resolved class does not sit under the parent's
      emitted name, the path now emits the class's own emitted name.
      `test_class_header_alias_other_scope` REFUSED→PASS over a 2-program
      manifest delta (0 PASS regressions, 0 new DIFF; the other moved to its
      hoisting seam), so the next adoption should read **1,652 PASS, DIFF 31**,
      BUILDFAIL **264**, REFUSED **7,210**.
      Iteration 747 synthesizes Struct-block `define_method` under LITERAL
      conditions (`cr_struct_static_pred` + `cr_emit_struct_defines`, including
      `elsif`/`else` chains and a literal-symbol `each`), refusing a
      non-static condition by name and recording the names for the
      `respond_to?` fold: `test_struct_block_define_method_cond`
      REFUSED→PASS over a one-program manifest delta (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,653 PASS, DIFF 31**,
      BUILDFAIL **264**, REFUSED **7,209**.
      Iteration 748 measured and REVERTED two frontier probes: `class Top::Foo`
      inside `module M` needs absolute declarations + lexical-constant
      qualification + multi-segment const-path mapping (the hand-edited file
      then stops on `Foo::X__Foo::LIM`), and extending the fresh-literal cast
      to `TY_DIR` narrows the receiver but the Dir translation arms still key
      on `comp_ntype` (the parked union-member gap). Counts stay **1,653 PASS /
      DIFF 31**, BUILDFAIL **264**, REFUSED **7,209**.
      Iteration 749 wraps a top-level `def Klass.m` (receiver a constant naming
      a program/builtin class) in its class/module reopening, and folds
      `const_get(:LITERAL)` to the program constant while routing a computed
      name through the gated `sp_const_get` program-constant dispatch:
      `test_const_computed_deferred` and `test_external_singleton_def`
      BUILDFAIL→PASS over a 3-program manifest delta (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,655 PASS, DIFF 31**,
      BUILDFAIL **264**, REFUSED **7,207**.
      Iteration 750 declares the synthesized `<Host>__sg_N` object-singleton
      classes, defers a top-level `def (obj).m` into `class <sg-class>` at the
      statement's position, and answers `respond_to?(:literal)` on a boxed
      value through the per-class `sp_respond_any` name table:
      `test_singleton_deep_paren_receiver` and
      `test_singleton_parent_object_poly_dispatch` BUILDFAIL→PASS; one new DIFF
      (`test_case_when_matcher_any_subject`, Crystal hoists type bodies, the
      METHOD-VERSION family; row owed at adoption). Manifest delta 3 programs,
      no PASS regression, so the next adoption should read **1,657 PASS, DIFF
      32**, BUILDFAIL **262**, REFUSED **7,207**.
      Iteration 751 gives a computed top-level `const_defined?` Ruby's
      positional answer through the gated `SpConstDef` runtime flag table (a
      class variable per top-level constant, set where its statement runs):
      `test_const_defined_deferred_early` BUILDFAIL→PASS over a one-program
      manifest delta (the fold is gated to all-top-level constants and the
      Object/top-level context, after a broader gate DIFFed two class-constant
      programs), so the next adoption should read **1,658 PASS, DIFF 32**,
      BUILDFAIL **261**, REFUSED **7,207**.
      Iteration 752 peels a def receiver's parentheses and, for a def whose
      receiver is a DIFFERENT class constant, emits it inside an ABSOLUTE
      reopening (`class ::OtherKlass`): `test_singleton_deep_paren_class_receiver`
      BUILDFAIL→PASS over a one-program manifest delta (0 PASS regressions, 0
      new DIFF), so the next adoption should read **1,659 PASS, DIFF 32**,
      BUILDFAIL **260**, REFUSED **7,207**.
      Iteration 753 folds a LITERAL `const_defined?` on a class constant
      (`cr_const_visible`: the class chain plus Object, honouring source order
      only for in-class-body calls): `test_const_defined_bare_in_class_method`
      and `test_module_const_defined` REFUSED→PASS over a 2-program manifest
      delta (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,661 PASS, DIFF 32**, BUILDFAIL **260**, REFUSED **7,205**.
      Iteration 754 folds `o.class.const_defined?(:X)` from the receiver's
      static object class through the same `cr_const_visible` table:
      `test_class_const_defined` REFUSED→PASS over a one-program manifest delta
      (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,662 PASS, DIFF 32**, BUILDFAIL **260**, REFUSED **7,204**.
      Iteration 755 folds a fresh array literal read at a constant index when
      the discarded elements are side-effect-free and the selected element is a
      Range literal, a read, or a constant (`[2..5, 1][0]` is a Range,
      `[x, 1].first` is `x`), so the expression takes its own type:
      `test_boxed_range_iterators` and `test_poly_walk_array_kinds`
      BUILDFAIL→PASS over a 22-program manifest delta (a broader first version
      produced 3 new DIFFs on concrete Hash/String/Array arms and was narrowed
      before landing; no PASS regressions), so the next adoption should read
      **1,664 PASS, DIFF 32**, BUILDFAIL **258**, REFUSED **7,204**.
      Iteration 756 adopts the driver's run `20261105-233409` at the
      iteration-753 HEAD: **PASS 1,660 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 251 /
      REFUSED 7,214** over 9,159 programs, 0 regressions against the 1,622
      baseline, its nine transitions exactly iterations 749–753. The baseline
      is re-baselined in place; the inventory drops the stale `display` row and
      adds the owed `test_case_when_matcher_any_subject` row (method-version,
      structural), leaving 32 rows (0 fixable, 26 structural, 6 environmental,
      0 owed). Iterations 754–755 landed after the run, so HEAD expects
      **1,663 PASS / DIFF 32**, BUILDFAIL **249**, REFUSED **7,213**.
      Iteration 757 replaces the named refusal for `split` on a union receiver
      with a runtime `case` (String/SpStr → `sp_ruby_split`, else a named
      NoMethodError; receiver/separator/limit evaluated before the dispatch), a
      pick-style length/size arm, and Ruby's empty-separator rule in
      `sp_ruby_split`: `test_split_nil_poly_receiver` BUILDFAIL→PASS and
      `test_string_split_empty_separator_limit` REFUSED→PASS (three recorded
      REFUSED→BUILDFAIL exposures), validated over all 170 `.split` users with
      no PASS regression. The manifest re-emits every program (unconditional
      prelude helper), so the next full run must confirm: expected **1,665
      PASS / DIFF 32**, BUILDFAIL **251**, REFUSED **7,209**.
      Iteration 758 casts a fresh-literal read's CLASS-VALUE element to the
      metaclass its constant names (`<Class>.class`):
      `test_members_reopened_builtin_cmethod` BUILDFAIL→PASS over a one-program
      manifest delta (0 PASS regressions, 0 new DIFF), so the next adoption
      should read **1,666 PASS, DIFF 32**, BUILDFAIL **250**, REFUSED **7,209**.
      Iteration 759 folds a pure LITERAL `if`/ternary predicate (with guards
      for a discarded branch that writes a variable and for a multi-statement
      taken branch in VALUE position), fixes `cr_emit_if_folded`'s `elsif`
      self-recursion the fold exposed, and routes `Hash#key(value)` through
      `sp_hash_key`: `test_poly_face_nilable_param` and
      `test_poly_string_length_chars` BUILDFAIL→PASS over a 13-program manifest
      delta (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,668 PASS, DIFF 32**, BUILDFAIL **248**, REFUSED **7,209**.
      Iteration 760 translates `Symbol#id2name` to `to_s` (including a
      fresh-literal index read cast to Symbol):
      `test_boxed_symbol_id2name_user` BUILDFAIL→PASS over a 2-program manifest
      delta (one recorded REFUSED→BUILDFAIL exposure; 0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,669 PASS, DIFF 32**,
      BUILDFAIL **248**, REFUSED **7,208**.
      Iteration 761 casts a fresh-literal read of a HASH element to the
      literal's own concrete type (`cr_lit_hash_ty`; a selected ARRAY literal
      stays uncast because the cast was measured to DIFF
      `test_combination_each_spread_value`):
      `test_exception_accessor_dispatch_same_name` BUILDFAIL→PASS over a
      2-program manifest delta (0 PASS regressions, 0 new DIFF), so the next
      adoption should read **1,670 PASS, DIFF 32**, BUILDFAIL **247**,
      REFUSED **7,208**.
      Iteration 762 emits a no-argument `Object.new` as `SpRbObject.new()`
      (`class SpRbObject < Reference`) only when the program declares a
      `class Object` body: `test_object_method_poly_receiver`
      BUILDFAIL→PASS over a 1-program manifest delta (0 PASS regressions, 0 new
      DIFF), and the latent `test_split_nil_poly_receiver` PASS is counted, so
      the next adoption should read **1,672 PASS, DIFF 32**, BUILDFAIL **246**,
      REFUSED **7,208**.
      Iteration 763 casts a constant-index read of a local whose only write is
      an array literal to a selected STRUCT element's type (with a
      structural-mutation guard): `test_poly_struct_long_class_name_aset`
      BUILDFAIL→PASS over a 2-program manifest delta (0 PASS regressions, 0 new
      DIFF), and the latent `test_boxed_range_iterators` PASS is counted, so
      the next adoption should read **1,674 PASS, DIFF 32**, BUILDFAIL **244**,
      REFUSED **7,208**.
      Iteration 764 folds `.first`/`.last` of a known-empty array literal
      (inline, or a local whose only write is `[]` and is never mutated) to
      `nil`, so the never-run safe-navigation body is not type-checked:
      `test_safe_nav_array_returning` BUILDFAIL→PASS over a 3-program manifest
      delta (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,675 PASS, DIFF 32**, BUILDFAIL **243**, REFUSED **7,208**.
      Iteration 765 widens the local-literal element cast to every user object
      and closes the two seams it exposes: a String-ish hash key that may be a
      mutable SpStr is converted with `to_s` through a single-evaluation `case`
      (Crystal's untyped `Hash#[]?` compared the SpStr by identity), and
      `equal?` on a boxed receiver goes through `sp_ident`. That is 4
      BUILDFAIL→PASS (`test_poly_append_reader_no_args`,
      `test_poly_binop_arm_fills_default`, `test_poly_reader_box_key`,
      `test_user_method_shared_builtin_name`) over a 77-program manifest delta,
      all re-run (0 PASS regressions, 0 new DIFF), so the next adoption should
      read **1,679 PASS, DIFF 32**, BUILDFAIL **239**, REFUSED **7,208**.
      Iteration 766 translates Range#% as Range#step with CRuby's measured
      answers (negative step → `[]`) and its two coercion TypeErrors plus
      `step can't be 0`, recognizing both the folded local write and the inline
      mixed-array read that select a Range: `test_boxed_range_percent`
      BUILDFAIL→PASS over a 1-program manifest delta (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,680 PASS, DIFF 32**,
      BUILDFAIL **238**, REFUSED **7,208**.
      Iteration 767 emits zero-argument `step` on a numeric union as one
      `SpStep0` iterator (`Iterator(Int64 | Float64)`, `size` = Infinity,
      `take(n)` materialized) and treats `.lazy` on it as identity (Crystal's
      Iterator has no `lazy`): `test_step_noarg_boxed_recv` BUILDFAIL→PASS over
      a 1-program manifest delta (0 PASS regressions, 0 new DIFF), so the next
      adoption should read **1,681 PASS, DIFF 32**, BUILDFAIL **237**,
      REFUSED **7,208**.
      Iteration 768 adopts driver run `20261106-044122` as the new baseline:
      **1,672 PASS, DIFF 32, BUILDFAIL 245, EXITDIFF 2, REFUSED 7,208**
      (`crystal_corpus_gate.sh` PASS, 0 regressions; its 32 DIFF programs match
      the inventory). The adoption corrects a two-count overstatement: the
      passes recorded as "latent" at 762–763 were already inside the run, so
      HEAD after the post-run iterations (764 +1, 765 +4, 766 +1, 767 +1) is
      **1,679 PASS, DIFF 32, BUILDFAIL 238, REFUSED 7,208**, and the next
      adoption should read that.
      Iteration 769 extends the union split dispatch to a REGEXP separator (a
      mutable-String element read from a mixed array is `Int64 | SpStr`):
      `test_boxed_split_regexp_limit` BUILDFAIL→PASS over a 1-program manifest
      delta (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,680 PASS, DIFF 32**, BUILDFAIL **237**, REFUSED **7,208**.
      Iteration 770 resolves a multi-assign RHS that is a zero-argument call to
      a method whose whole body is one array literal, and casts each in-range
      target of a mixed literal to its element type:
      `test_issue_2924` BUILDFAIL→PASS over a 1-program manifest delta (0 PASS
      regressions, 0 new DIFF), so the next adoption should read **1,681 PASS,
      DIFF 32**, BUILDFAIL **236**, REFUSED **7,208**.
      Iteration 771 adopts driver run `20261106-054403` as the new baseline:
      **1,679 PASS, DIFF 32, BUILDFAIL 238, EXITDIFF 2, REFUSED 7,208**
      (`crystal_corpus_gate.sh` PASS, 0 regressions; its 32 DIFF programs match
      the inventory; its 7 transitions are exactly iterations 764–767). With
      post-run iterations 769 (+1) and 770 (+1), HEAD is **1,681 PASS, DIFF 32,
      BUILDFAIL 236, REFUSED 7,208**, and the next adoption should read that.
      Iteration 772 types an early `return []` beside a method's non-empty
      object-array tail literal as `Array(<class>).new`
      (`cr_ret_empty_array_class`): `test_poly_str_delete_chain`
      BUILDFAIL→PASS over a 2-program manifest delta (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,682 PASS, DIFF 32**,
      BUILDFAIL **235**, REFUSED **7,208**.
      Iteration 773 casts a selected array-literal element only when the read is
      immediately a call's receiver (excluding the `combination`/`permutation`
      family, whose value position is not modelled):
      `test_boxed_range_user_iterator` BUILDFAIL→PASS over a 1-program manifest
      delta (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,683 PASS, DIFF 32**, BUILDFAIL **234**, REFUSED **7,208**.
      Iteration 774 adopts driver run `20261106-063737` as the new baseline:
      **1,683 PASS, DIFF 32, BUILDFAIL 234, EXITDIFF 2, REFUSED 7,208**
      (`crystal_corpus_gate.sh` PASS, 0 regressions; its 32 DIFF programs match
      the inventory; its 4 transitions are exactly iterations 769, 770, 772 and
      773). Baseline and HEAD are the same; the next adoption should read it.
      Iteration 775 adds one-argument arms to the per-class boxed dispatch
      (scalar unbox functions, `sp_unbox_as` for user classes and poly
      containers, per-arm arity checks), unboxes a boxed
      `length`/`size`/`bytesize`/`ord` to Int64, teaches `sp_send_any` those
      String/Symbol readers, and unwraps `SpValue` operands in `sp_cmp_any`:
      `test_poly_dispatch_hash_param_variant` BUILDFAIL→PASS over a 227-program
      manifest delta, all re-run (0 PASS regressions, 0 new DIFF), so the next
      adoption should read **1,684 PASS, DIFF 32**, BUILDFAIL **233**,
      REFUSED **7,208**.
      Iteration 776 raises Ruby's exact `NoMethodError` message at run time for
      a method neither Ruby's Dir (plus Enumerable/Object) nor Crystal defines,
      keyed on the receiver's folded element type (`cr_local_folded_elem_ty`):
      `test_boxed_dir_inspect` BUILDFAIL→PASS over a 1-program manifest delta
      (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,685 PASS, DIFF 32**, BUILDFAIL **232**, REFUSED **7,208**.
      Iteration 777 expands a compound arithmetic assignment on a nilable
      Integer ivar through `sp_nilint_op`, which raises Ruby's
      `NoMethodError: undefined method 'op' for nil` (and the coerced TypeError
      for `&`, and for a nil operand) with floor division for `/`:
      `test_nil_free_method_version` BUILDFAIL→PASS over a 1-program manifest
      delta (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,686 PASS, DIFF 32**, BUILDFAIL **231**, REFUSED **7,208**.
      Iteration 778 emits one-argument `sleep`/`Kernel.sleep`/`::Kernel.sleep`
      through `sp_sleep`, which returns Ruby's Integer seconds slept (truncated
      elapsed; 0 for a zero duration) and raises the negative-duration and
      non-Number errors: `test_sleep_return_value` BUILDFAIL→PASS over a
      2-program manifest delta (0 PASS regressions, 0 new DIFF), so the next
      adoption should read **1,687 PASS, DIFF 32**, BUILDFAIL **230**,
      REFUSED **7,208**.
      Iteration 779 adopts driver run `20261106-073033` as the new baseline:
      **1,687 PASS, DIFF 32, BUILDFAIL 230, EXITDIFF 2, REFUSED 7,208**
      (`crystal_corpus_gate.sh` PASS, 0 regressions; its 32 DIFF programs match
      the inventory; its 4 transitions are exactly iterations 775–778).
      Baseline and HEAD are the same; the next adoption should read it.
      Iteration 780 emits a `<<` on a hash/array element that may be a mutable
      String or nil as a single-evaluation `case` (`when Nil` raises Ruby's
      NoMethodError, else `sp_str_shovel`), recognised by the dedicated
      `cr_shovel_recv_may_spstr` (a general `cr_value_may_spstr` widening was
      measured to regress 5 PASSes and add 2 DIFFs and was narrowed):
      `test_string_param_or_arm_handle` BUILDFAIL→PASS over a 2-program manifest
      delta (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,688 PASS, DIFF 32**, BUILDFAIL **229**, REFUSED **7,208**.
      Iteration 781 dispatches `instance_variable_get` (one Symbol argument) to
      a per-class `sp_ivar_get` reader with a generic nil answer, gated by a
      pre-scan; Struct members are not ivars and answer nil. That is 4 gains
      (`test_computed_ivar_get_direct`, `test_computed_ivar_get_self`,
      `test_computed_ivar_get_poly`, `test_poly_ivar_get_nil_bool`) plus one
      recorded REFUSED→BUILDFAIL exposure over a 7-program manifest delta, all
      re-run (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,692 PASS, DIFF 32**, BUILDFAIL **226**, REFUSED **7,207**.
      Iteration 782 emits the `RUBY_*`/`RUBY_PATCHLEVEL` engine constants a
      program reads (and does not write), gated by a pre-scan, with the C
      backend's values; `RUBY_VERSION`/`RUBY_ENGINE_VERSION` are skipped because
      the oracle patch level differs (a measured oracle-drift DIFF). That is 2
      gains (`test_symbol_id2name_ruby_desc_minmax`, `test_ruby_revision`) over
      a 2-program manifest delta, both re-run (0 PASS regressions, 0 new DIFF),
      so the next adoption should read **1,694 PASS, DIFF 32**, BUILDFAIL
      **224**, REFUSED **7,207**.
      Iteration 783 models Ruby's mutable `String#dup` as a call argument and
      adds a `String | SpStr` index store (`sp_spstr_store_or`, with the
      immutable/frozen, container and nil arms) and a POLY-parameter dup
      binding: `test_issue_3172` BUILDFAIL→PASS and
      `test_string_index_write_boxed` REFUSED→PASS over a 5-program manifest
      delta, all re-run (one recorded REFUSED→BUILDFAIL exposure, 0 PASS
      regressions, 0 new DIFF), so the next adoption should read **1,696 PASS,
      DIFF 32**, BUILDFAIL **224**, REFUSED **7,205**.
      Iteration 784 adopts driver run `20261106-085643` as the new baseline:
      **1,696 PASS, DIFF 32, BUILDFAIL 226, EXITDIFF 2, REFUSED 7,203**
      (`crystal_corpus_gate.sh` PASS, 0 regressions; its 32 DIFF programs match
      the inventory; its 9 transitions are exactly iterations 780–783 plus two
      recorded REFUSED→BUILDFAIL exposures). Baseline and HEAD are the same; the
      next adoption should read it.
      Iteration 785 adds `instance_variable_set` over a class's declared ivars
      (`sp_ivar_set` per class, nil-assignment widening, a literal-Symbol call
      arm restricted to user-object receivers, and a no-op for `x = x`): 5 gains
      over a 12-program manifest delta, all re-run (2 recorded
      REFUSED→BUILDFAIL exposures, 0 PASS regressions, 0 new DIFF), so the next
      adoption should read **1,701 PASS, DIFF 32**, BUILDFAIL **223**,
      REFUSED **7,196**.
      Iteration 786 lets a local's literal read cast a selected ARRAY element
      when the read is a call receiver (same combinator exclusion as the inline
      arm): `test_user_join_on_block_param` BUILDFAIL→PASS over a 6-program
      manifest delta, all re-run (0 PASS regressions, 0 new DIFF), so the next
      adoption should read **1,702 PASS, DIFF 32**, BUILDFAIL **222**,
      REFUSED **7,196**.
      Iteration 787 emits a zero-argument `count` on a union receiver through
      `sp_count0` (per-kind arms from CRuby's measured answers plus one arm per
      emitted class; no generic, which would swallow the union):
      `test_poly_string_count_object_count` BUILDFAIL→PASS over a 2-program
      manifest delta (0 PASS regressions, 0 new DIFF), so the next adoption
      should read **1,703 PASS, DIFF 32**, BUILDFAIL **221**,
      REFUSED **7,196**.
      Iteration 789 adopts driver run `20261106-094727` as the new baseline:
      **1,703 PASS, DIFF 32, BUILDFAIL 224, EXITDIFF 2, REFUSED 7,198**
      (`crystal_corpus_gate.sh` PASS, 0 regressions; its 32 DIFF programs match
      the inventory; its transitions are exactly iterations 785–787 plus their
      recorded REFUSED→BUILDFAIL exposures). Baseline and HEAD are the same;
      the next adoption should read it.
      Iteration 790 folds `<=>` between two class-name constants to Ruby's
      `Module#<=>` ancestry answer (0/-1/1/nil):
      `test_class_spaceship` BUILDFAIL→PASS over a 1-program manifest delta
      (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,704 PASS, DIFF 32**, BUILDFAIL **223**, REFUSED **7,198**.
      Iteration 791 adds a gated `SpClassName#new(msg)` constructor-by-name
      (native exceptions directly, user exception classes through their emitted
      class, other names through the gated `SpNamedError`) and a gated
      `Exception#set_backtrace` recording `sp_bt`, in a pre-scan that excludes
      the ordinary `Foo.new(x)` constructor shape: `test_poly_set_backtrace`
      BUILDFAIL→PASS over a 6-program manifest delta, all re-run (0 PASS
      regressions, 0 new DIFF), so the next adoption should read **1,705 PASS,
      DIFF 32**, BUILDFAIL **222**, REFUSED **7,198**.
      Iteration 792 routes `prepend` on a maybe-mutable-String receiver through
      `sp_mut_prepend` (in-place SpStr arm; Ruby's NoMethodError otherwise):
      `test_string_boxed_local_container_element` BUILDFAIL→PASS over a 7-program
      manifest delta, all re-run (one recorded REFUSED→BUILDFAIL exposure, 0 PASS
      regressions, 0 new DIFF), so the next adoption should read **1,706 PASS,
      DIFF 32**, BUILDFAIL **222**, REFUSED **7,197**.
      Iteration 793 translates `raise <class value>[, msg]` into a per-class
      chain (an instance re-raise arm for the no-message form, native and
      constructible user exception classes, a TypeError else) and dispatches a
      zero-argument user method on a rescued exception over the program's
      exception classes: `test_raise_class_value_user_method` BUILDFAIL→PASS
      over a 3-program manifest delta, all re-run (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,707 PASS, DIFF 32**,
      BUILDFAIL **221**, REFUSED **7,197**.
      Iteration 794 adopts driver run `20261106-105102` as the new baseline:
      **1,707 PASS, DIFF 32, BUILDFAIL 221, EXITDIFF 2, REFUSED 7,197**
      (`crystal_corpus_gate.sh` PASS, 0 regressions; its 32 DIFF programs match
      the inventory; its transitions are exactly iterations 790–793 plus one
      recorded REFUSED→BUILDFAIL exposure). Baseline and HEAD are the same; the
      next adoption should read it.
      Iteration 795 adds `cr_value_emitted_string` (a poly local whose only
      write is a fresh mixed-literal String read cast by the index emitter) and
      uses it in the `String#lines`, `String#scan` and local `dup`-to-SpStr
      gates: `test_share_strings_boxed_fresh_array_element_arg`
      BUILDFAIL→PASS over a 2-program manifest delta (0 PASS regressions, 0 new
      DIFF), so the next adoption should read **1,708 PASS, DIFF 32**,
      BUILDFAIL **220**, REFUSED **7,197**.
      Iteration 798 gives a bare lazy-init getter (a pinned-boxed Array ivar
      returned behind an `if @x.nil?` init) a non-nil assertion, a boxed push
      and container-holder treatment in the poly-dispatch seam (plus
      `cr_call_may_nil`'s inherited-method lookup):
      `test_ivar_lazy_init_push_via_inherited_getter` BUILDFAIL→PASS over a
      20-program manifest delta, all re-run (0 PASS regressions, 0 new DIFF),
      so the next adoption should read **1,709 PASS, DIFF 32**, BUILDFAIL
      **219**, REFUSED **7,197**.
      Iteration 799 adopts driver run `20261106-115433` as the new baseline:
      **1,709 PASS, DIFF 32, BUILDFAIL 219, EXITDIFF 2, REFUSED 7,197**
      (`crystal_corpus_gate.sh` PASS, 0 regressions; its 32 DIFF programs match
      the inventory; its transitions are exactly iterations 795 and 798).
      Baseline and HEAD are the same; the next adoption should read it.
      Iteration 800 emits the analyzer's `sort_by.with_index` desugar pair as a
      Crystal Tuple (positional key-block destructuring) and a blockless
      `sort_by` as `Enumerator.new(recv)` (Ruby's original-order Enumerator):
      `test_sort_by_with_index_offset` BUILDFAIL→PASS over a 1-program manifest
      delta (0 PASS regressions, 0 new DIFF), so the next adoption should read
      **1,710 PASS, DIFF 32**, BUILDFAIL **218**, REFUSED **7,197**.
      Iteration 801 gates the `exist?` -> `exists?` rename to the File/Dir/
      FileTest class values (a user module's `module_function :exist?` kept
      naming a method that did not exist): `test_i1035` BUILDFAIL→PASS over a
      one-program manifest delta, all 40 `.exist?` users re-run (0 PASS
      regressions, 0 new DIFF), so the next adoption should read **1,711 PASS,
      DIFF 32**, BUILDFAIL **217**, REFUSED **7,197**.
      Iteration 802 casts a Range bound read out of a mixed-literal local to
      the selected element's type (Crystal's element union made the Range's
      `each` fail to compare): `test_range_local_passed_to_call`
      BUILDFAIL→PASS over a 2-program manifest delta, both re-run (0 PASS
      regressions, 0 new DIFF), so the next adoption should read **1,712 PASS,
      DIFF 32**, BUILDFAIL **216**, REFUSED **7,197**.
      Iteration 803 gives Time#to_f and Time - Time Ruby's whole-nanosecond
      division (plus gated Time arms on the boxed to_i/to_f helpers and an
      `eql?` -> `==` translation for a maybe-Time receiver):
      `test_time_in_container` and `test_time_to_f_nanosecond_count`
      BUILDFAIL→PASS over a 7-program manifest delta, all re-run (0 PASS
      regressions, 0 new DIFF), so the next adoption should read **1,714 PASS,
      DIFF 32**, BUILDFAIL **214**, REFUSED **7,197**.
      Iteration 804 spells `Enumerable#find_index` as Array `index` (the same
      `==`, same nil) and materializes a Hash receiver's `[k, v]` pairs before
      the index: `test_find_index_miss_nil_local` BUILDFAIL→PASS and
      `test_more_truthies_nil_compare` REFUSED→PASS over a 4-program manifest
      delta, all re-run (2 recorded REFUSED→BUILDFAIL exposures, 0 PASS
      regressions, 0 new DIFF), so the next adoption should read **1,716 PASS,
      DIFF 32**, BUILDFAIL **215**, REFUSED **7,194**.
      Iteration 805 gives `Exception#exception` Ruby's rule (identity for the
      same object, otherwise a copy of the receiver's class carrying the
      argument's message): `test_exception_exception_self` BUILDFAIL→PASS over
      a one-program manifest delta (0 PASS regressions, 0 new DIFF), so the
      next adoption should read **1,717 PASS, DIFF 32**, BUILDFAIL **214**,
      REFUSED **7,194**.
      The driver's full run `20261107-164924` (at the 805 HEAD) reads **1,716
      PASS / DIFF 33 / BUILDFAIL 214 / REFUSED 7,194** — every gain above
      confirmed, but one regression: `test_issue_3116` PASS→DIFF (its emit hash
      equals the adopted baseline's, so the earlier PASS was a reused delta
      verdict). Iteration 806 restores it: CRuby answers sign `-1` at every
      negative integer `Math.lgamma` pole, so both call sites override the
      interval helper there, leaving the unconditional prelude untouched
      (manifest delta 3 programs, all re-run; the other two hold). HEAD is back
      to **1,717 PASS / DIFF 32 / BUILDFAIL 214 / REFUSED 7,194**; the run is
      not adopted because it predates the fix.
      Iteration 807 casts a constant index (0/1) of a `Math.lgamma` result to
      its element type (the log Float, the sign Int), so `r[0].finite?` resolves:
      `test_issue_3016` BUILDFAIL→PASS over a 2-program manifest delta (the
      other lgamma user holds PASS), so the next run should read **1,718 PASS,
      DIFF 32**, BUILDFAIL **213**, REFUSED **7,194**.
      Iteration 808 drops a splat of a statically EMPTY array literal (it
      unioned `SpValue` into the literal's element type) and dispatches
      `size`/`length` on an auto-splat block parameter through `sp_len_any`:
      `test_array_literal_minmax_splat` BUILDFAIL→PASS over a 2-program
      manifest delta (iteration 800's `test_sort_by_with_index_offset` re-emits
      and stays PASS), so the next run should read **1,719 PASS, DIFF 32**,
      BUILDFAIL **212**, REFUSED **7,194**.
      Iteration 809 dispatches a one-argument `find_index` on a poly receiver
      (Array → `index`, Hash → pair map then `index`, else NoMethodError) and
      emits the Hash `to_a` hop of the Enumerable passthrough as pair Arrays:
      `test_find_index_miss_own_def` REFUSED→PASS over a one-program manifest
      delta, so the next run should read **1,720 PASS, DIFF 32**, BUILDFAIL
      **212**, REFUSED **7,193**.
      Iteration 810 lets `equal?` on a POLY/unknown receiver use sp_ident
      (excluding a mixed-literal element receiver, whose next seam is the
      Random/ARGF class-name rung): `test_array_delete_user_eq_return`
      BUILDFAIL→PASS over a 3-program manifest delta (the other two hold), so
      the next run should read **1,721 PASS, DIFF 32**, BUILDFAIL **211**,
      REFUSED **7,193**.
      Iteration 811 adopts the driver's FULL run `20261107-182421` as the new
      baseline: **1,721 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 210 / REFUSED
      7,194** (`crystal_corpus_gate.sh` PASS, 0 regressions; its 13 transitions
      are exactly iterations 800–810: twelve PASS gains and one recorded
      REFUSED→BUILDFAIL exposure; the DIFF set matches the 32-row inventory).
      The baseline is re-baselined in place and HEAD equals it.
      Iteration 812 makes an ordinary method call on a definite nil receiver
      raise Ruby's `NoMethodError: undefined method '…' for nil` (the narrow
      form of iteration 796's reverted broad arm, with operator/safe-nav/
      NilClass-surface gates): `test_issue_2949` and
      `test_return_nil_call_scalar_return` BUILDFAIL→PASS over a 5-program
      manifest delta, all re-run (0 PASS regressions, 0 new DIFF), so the next
      run should read **1,723 PASS, DIFF 32**, BUILDFAIL **208**, REFUSED
      **7,194**.
      Iteration 813 emits Exception#<=> on a rescued binding as a per-class
      case (the program exception classes' own method) plus Ruby's Object#<=>
      identity rule: `test_object_spaceship_exception_own_cmp`
      BUILDFAIL→PASS over a one-program manifest delta, so the next run should
      read **1,724 PASS, DIFF 32**, BUILDFAIL **207**, REFUSED **7,194**.
      Iteration 814 lands the sized Random/ARGF rung (gated `sp_class_of_more`
      names, an `IO::ARGF` inspect reopen, and the parser's
      `{ |_spx| _spx.class }` `&:sym` desugar rendered): `test_box_random_argf`
      BUILDFAIL→PASS over a 5-program manifest delta, all re-run (one
      REFUSED→BUILDFAIL exposure, 0 PASS regressions, 0 new DIFF), so the next
      run should read **1,725 PASS, DIFF 32**, BUILDFAIL **207**, REFUSED
      **7,193**.
      Iteration 815 maps `clear` on a String literal receiver to
      `SpStr.wrap(…).clear` (the corpus oracle runs CRuby without
      `--enable-frozen-string-literal`, so a literal is mutable):
      `test_issue_3314_clear_direct_receiver` BUILDFAIL→PASS over a one-program
      manifest delta, so the next run should read **1,726 PASS, DIFF 32**,
      BUILDFAIL **206**, REFUSED **7,193**.
      Iteration 816 adopts the driver's FULL run `20261107-191646` as the new
      baseline: **1,726 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 206 / REFUSED
      7,193** (`crystal_corpus_gate.sh` PASS, 0 regressions; its 6 transitions
      are exactly iterations 812–815: five PASS gains and one recorded
      REFUSED→BUILDFAIL exposure; the DIFF set matches the 32-row inventory).
      The baseline is re-baselined in place and HEAD equals it.
      Iteration 817 dispatches a zero-argument `exclude_end?` on a POLY/union
      receiver (Range arm, Ruby's NoMethodError otherwise):
      `test_poly_range_exclude_end` BUILDFAIL→PASS over a one-program manifest
      delta, so the next run should read **1,727 PASS, DIFF 32**, BUILDFAIL
      **205**, REFUSED **7,193**.
      Iteration 818 gives the four `Process::Tms` CPU-time readers Ruby's
      NoMethodError on a receiver the index emitter narrowed to a String
      (`["s", 0][0].utime`) via the new `cr_recv_reads_string`:
      `test_boxed_tms_times` BUILDFAIL→PASS over a one-program manifest delta,
      so the next run should read **1,728 PASS, DIFF 32**, BUILDFAIL **204**,
      REFUSED **7,193**.
      Iteration 819 answers Struct#deconstruct_keys from the member list (a
      gated synthesized method that keys the Hash by the GIVEN String/Symbol
      and raises Ruby's TypeError otherwise):
      `test_boxed_struct_deconstruct_keys_shared_key` BUILDFAIL→PASS over a
      one-program manifest delta, so the next run should read **1,729 PASS,
      DIFF 32**, BUILDFAIL **203**, REFUSED **7,193**.
      Iteration 820 answers MatchData#deconstruct_keys for a LITERAL pattern's
      named groups (compile-time Symbols, a delete-on-take copy so a miss or a
      repeated name answers {} as CRuby does):
      `test_matchdata_deconstruct_keys_type` BUILDFAIL→PASS over a one-program
      manifest delta, so the next run should read **1,730 PASS, DIFF 32**,
      BUILDFAIL **202**, REFUSED **7,193**.
      Iteration 902 lands `Array#fill` with a value of a FOREIGN element kind:
      a literal receiver (or a local whose only write is one) is pinned into
      the boxed carrier by `cr_scan_fill_boxing` and the call routes through
      `sp_arr_fill`, whose `sp_fill_elem(a : Array(SpValue), v)` boxes the
      value; a mutable-String value stays refused (the shared-handle rung).
      `test_array_fill_incompatible` BUILDFAIL→PASS over a one-program
      manifest delta, so the run after that should read **1,821 PASS, DIFF
      31**, BUILDFAIL **156**, REFUSED **7,150**.
      Iteration 903 makes `IO#sync=` answer its ARGUMENT on every receiver
      kind (Crystal's setter takes a Bool and answers it; a union receiver had
      no `sync=` at all) through the gated `sp_io_sync_assign`, whose fallback
      raises Ruby's NoMethodError for a non-IO, with
      `cr_recv_may_io_mixed`/`cr_io_sync_assign_call` gating the union
      receiver and the setter-value wrappers:
      `test_io_sync_assign_value` BUILDFAIL→PASS over a two-program manifest
      delta, so the run after that should read **1,822 PASS, DIFF 31**,
      BUILDFAIL **155**, REFUSED **7,150**.
      Iteration 904 translates Ruby's `\uHHHH`/`\u{...}` CODEPOINT escapes
      (a brace list expands to its characters; the metacharacters they name are
      escaped, so `\u{2e}` is a literal dot) at compile time for a regexp
      literal and for a `Regexp.new("literal")` pattern, and through the gated
      runtime `sp_regexp_new_any` for a COMPUTED pattern (whose four invalid
      forms raise Ruby's own `RegexpError` texts and whose Crystal
      `ArgumentError` becomes that class): `test_regexp_unicode_escape`
      BUILDFAIL→PASS over a nine-program manifest delta (eight baselined PASSes
      re-ran and held), so the run after that should read **1,823 PASS, DIFF
      31**, BUILDFAIL **154**, REFUSED **7,150**. Iteration 905 gives `delete`
      on a boxed/poly receiver a runtime kind dispatch: the poly `sp_*_any`
      family gains `sp_delete_any` (Array → `a.delete(v)`, Hash → the key found
      by the Hash protocol then deleted, String/SpStr → the stripped copy,
      catch-all → Ruby's NoMethodError), gated off the `ENV` constant and any
      program that defines a `delete` of its own: `test_poly_delete_dispatch`
      BUILDFAIL→PASS over a five-program manifest delta (two baselined PASSes
      held, two BUILDFAILs unchanged), so the run after that should read
      **1,824 PASS, DIFF 31**, BUILDFAIL **153**, REFUSED **7,150**.
      Iteration 906 gives an index read on a POLY/union receiver (a local whose
      single write is a call whose return the analyzer widened, with a String
      key) the gated `sp_aref_any`: a Hash arm answers `h[k]?` (Ruby's nil on a
      miss) and the catch-all raises Ruby's `undefined method '[]' for an
      instance of <class>`; an ungated arm regressed six baselined PASSes (five
      `ENV` reads and one Struct read behind a block parameter), so the gate is
      the local-single-write-call shape plus "no program-defined `[]`" —
      `test_return_unify_int_vs_pointer` BUILDFAIL→PASS over a five-program
      manifest delta (three baselined PASSes held, one BUILDFAIL unchanged), so
      the run after that should read **1,825 PASS, DIFF 31**, BUILDFAIL **152**,
      REFUSED **7,150**.
      Iteration 907 lands the begin/rescue VALUE union of
      `test/issue_3120`, whose Crystal type is `body | rescued exception` while
      the analyzer types it as the exception alone: `key`/`receiver`/`message`/
      `result` on such a local go through `sp_*_any` dispatch helpers (the
      exception arm answers, the unrestricted arm raises Ruby's NoMethodError),
      the two Hash `sp_hash_fetch` overloads set a new `sp_receiver` for
      `KeyError#receiver`, and a value-position `next` on a stored blockless
      Enumerator raises Ruby's StopIteration (with the source as `#result`)
      where Crystal's `Iterator#next` merely RETURNS the `Iterator::Stop`
      sentinel — BUILDFAIL→PASS over a two-program manifest delta (the other a
      baselined PASS reaching the same helper), so the run after that should
      read **1,826 PASS, DIFF 31**, BUILDFAIL **151**, REFUSED **7,150**.
      Iteration 908 makes `+`/`-`/`*` on a polymorphism raise Ruby's exception
      class through one shared kind predicate (`sp_binop_knows`) plus a
      `sp_sub_any` arm: `test/poly_arithmetic_invalid_raises` BUILDFAIL→PASS.
      Iteration 909 widens a slot written only through
      `instance_variable_set(:@x, mutable_string)` to `String | SpStr` and keeps
      the handle (`test/ivar_set_shared_string_slot` BUILDFAIL→PASS).
      Iteration 910 makes a REBINDING of an already-declared local to a bare
      `[]` ask the same push-evidence question the declaration asked
      (`cr_find_pushed_elem`), so the Crystal slot keeps one array carrier
      instead of the declaration's `Array(T)` beside a later `Array(SpValue)`
      — `test/iter_bound_evaluated_once` BUILDFAIL→PASS over a two-program
      manifest delta, so HEAD reads **1,829 PASS, DIFF 31**, BUILDFAIL **148**,
      REFUSED **7,150**.
      Iteration 911 ends the poly-setter arm's LOCAL-receiver restriction: a
      CALL receiver is bound once (`__spsetrN`) and, in VALUE position, the
      argument is bound after it and ANSWERED (Crystal's `o.x = v` answers the
      writer's own value), with a `when Hash` arm for `default=` through
      `sp_hash_default_set`; a `default` READ on a `TY_POLY` receiver dispatches
      per program class plus Hash; and the runtime reopens `class Hash(K, V)`
      with `sp_default=`/`default` (Crystal has neither) whose value also feeds
      `@block`, so `Hash#[]` answers it — `test/poly_writer_builtin_default`
      BUILDFAIL→PASS, so HEAD reads **1,830 PASS, DIFF 31**, BUILDFAIL **147**,
      REFUSED **7,150**. Iteration 912 gives the nil-answering calls on a
      NILABLE user object their Crystal forms (`sp_eql_opt` for a class's own
      `eql?`, a nil-tolerant receiver read in the `sp_nil_pred` arm, `hash` in
      the nil-tolerant name list, and `sp_frozen_opt` since Crystal's `Nil`
      has no `frozen?`) — `test/nil_answer_user_object` BUILDFAIL→PASS, so HEAD
      reads **1,831 PASS, DIFF 31**, BUILDFAIL **146**, REFUSED **7,150**.
      Iteration 913 lands the `this 'initialize' doesn't initialize instance
      variable` cluster as its two measured checks: an ivar an ANCESTOR's
      `initialize` assigns is declared nilable when a SUBCLASS defines its own
      `initialize` that skips it (`cr_subclass_init_skips_ivar`, and the poly
      declaration branch stops re-declaring an inherited slot), and a
      self-referential initializer value is made typeable by emitting a
      `self.m(...)` call inside `initialize` BARE and seeding an ivar assigned
      a value that mentions `self` with `uninitialized(T)` — **5
      BUILDFAIL→PASS** (`test_issue229_uncalled_cls_method`,
      `test_inherited_factory_poly_param_narrow_attr`,
      `test_value_class_self_call_in_initialize`,
      `test_super_initialize_begin_else`,
      `test_super_initialize_tail_rescue_mod`) with 2 BUILDFAIL→DIFF steps
      whose inventory rows are owed at adoption, so HEAD reads **1,836 PASS,
      DIFF 33**, BUILDFAIL **139**, REFUSED **7,150**. Iteration 914 gives the
      per-class `sp_ivar_set` an arm for a CONTAINER-typed ivar
      (`cr_ivar_slot_type` spells the declaration's own slot type, so a
      concrete container unboxes through `sp_unbox_as`, a `TY_POLY` slot keeps
      the boxed value, a Symbol slot reads `raw.as(Symbol)`, and a boxed
      carrier is refused by name) — `test_array_push_stmt_ivar_set_by_name`
      DIFF→PASS with the manifest delta exactly that program, so HEAD reads
      **1,837 PASS, DIFF 32**, BUILDFAIL **139**, REFUSED **7,150** (one
      inventory row still OWED at adoption,
      `test_ivar_recv_before_boxed_index_user_brackets`).
      Iteration 916 lands the frozen model for a user object (a gated
      `FrozenError` class plus the `SpFrz` identity registry, `freeze`/
      `frozen?` call arms, and write-site checks on ivar/attr/Struct-member/
      `instance_variable_set` mutations, with Ruby's message through
      `inspect`), fixing five emitter gaps it exposed (the `initialize`
      sequence, the endless-def value arm, `e.message`'s non-nil fallback,
      Ruby's boxed `Array#insert` padding, and a value-position
      `repeated_permutation`): **8 REFUSED→PASS** with 0 PASS regressions, one
      REFUSED→DIFF (`test_dir_entries_children`, row OWED) and four
      REFUSED→BUILDFAIL exposures at each program's next seam, so HEAD reads
      **1,845 PASS, DIFF 33**, BUILDFAIL **143**, REFUSED **7,137**.
      Iteration 917 measured the assigned "mutable-String block-parameter
      marking" and disproved half its premise (the second program's first error
      is `sp_concat_n`'s missing `String` receiver — Crystal 1.21 removed
      `String#concat` — not an argument-type mismatch), then landed the
      statically FROZEN String receiver: `cr_recv_is_frozen_string` proves an
      inline `<string>.freeze` or a local whose only write is one, and
      `concat`/`<<` on it emit Ruby's exact
      `FrozenError: can't modify frozen String: <inspect>` inline —
      `test_string_concat_value_snapshot` BUILDFAIL→PASS, manifest delta
      exactly one program, so HEAD reads **1,847 PASS, DIFF 33**, BUILDFAIL
      **141**, REFUSED **7,136**. The same turn ADOPTED the driver's delta run
      `20261111-084748` (1,846 PASS, 0 regressions, 55 forward transitions) and
      reconciled its three owed inventory rows (33 rows, clean). The block
      marking itself is corpus-neutral for its program (three measured seams,
      now in STATE's `## NEXT`).
      Iteration 30 (2026-11-13) emits a `keyword_init: true` Struct's
      constructor as Crystal's keyword form (`def initialize(*, @a : T, ...)`,
      with iteration 29's `T? = nil` defaults when a site omits a member) and
      lifts the refusal for one literal symbol-keyed keyword list whose every key
      is a member, walking the parent chain for the inherited `keyword_init` fact
      — **3 REFUSED→PASS** (`struct_kw`, `struct_inherit`,
      `reader_override_struct_member`) plus one REFUSED→BUILDFAIL exposure
      (`struct_keyword_init_inspect`, whose next seam is the class-value
      rendering) and one *refused* nil-argument shape (`cr_arg_static_index_miss`
      keeps `struct_member_array_literal_element` honest instead of shipping a
      raising read), so HEAD reads **1,953 PASS, DIFF 33, BUILDFAIL 104,
      REFUSED 7,067**.
      Iterations 41–42 (2026-11-18) land the respond_to? family: the
      builtin-receiver census (the generated facts rows as data, Object's
      public surface, the per-class runtime `sp_respond_any` tables) reads
      **9 REFUSED→PASS** with 2 exposures, and iteration 43 the CLASS-OBJECT
      twin — a peeled ConstantReadNode/ConstantPathNode receiver answered
      from the three facts, the program cmethod chain with its declared
      visibility, the BAC cmethod census included as data, `class_only_method`
      as `!is_module`, the exported Class/Module surface lists, and a
      MEASURED completeness whitelist (String/Integer/Float/Array/Range/
      Symbol/Mutex/Comparable/Enumerable/Struct/Data/Time/NilClass/
      TrueClass/FalseClass/MatchData/Rational/Queue/Proc/Object) whose
      misses answer CRuby's exact false while every other core receiver
      (Hash/Fiber/Thread/Kernel/Math/IO/Process/GC/Regexp/Random/Dir/File)
      keeps its named refusal, with `GC.count`/`GC.total_time` named as
      unanswerable — **6 REFUSED→PASS** over the 41-program bucket
      (`core_class_respond_to_private`, `respond_to_struct_data`,
      `respond_to_class_builtins`, `respond_to_core_class_and_module`,
      `respond_to_core_class_surface`, `respond_to_def_self_method`),
      0 PASS lost, 0 new DIFF, 0 BUILDFAIL exposures, so HEAD reads
      **PASS 2,128 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 105 / REFUSED 6,891
      expected** (manifest 2,267 emitted / 9,159; gate green, agree=124).
      Iteration 44 lands the IO handle: `respond_to?` on a receiver
      `cr_recv_is_plain_io` PROVES is a Ruby IO (the three stdio streams with no
      write to them, `IO.new`/`open`/`for_fd`/`popen`/`sysopen`, an `IO.pipe` end
      including the `r, w = IO.pipe` multi-assign target, a single-write local
      bound to one) answers the MEASURED surface — `cr_io_own_method_names`(77)
      ∪ `cr_enum_method_names`(61) ∪ Object's public surface, every name checked
      against the corpus's CRuby 4.0.9 — statically for a literal name and
      through the gated `sp_io_respond_to` table for a computed one, while
      File/StringIO/ARGF/sockets, which share the analyzer's one `TY_IO` kind,
      keep their refusal; the io/console stand-down reads the loader's registry
      (`sp_feature_required`), because a require leaves no node in the table —
      **1 REFUSED→PASS** (`io_respond_to_winsize_no_console`) over a one-program
      manifest delta, 0 PASS lost, 0 new DIFF, 0 exposures, so HEAD reads **PASS
      2,129 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 105 / REFUSED 6,890 expected**
      (manifest 2,268 emitted; gate green, agree=125 with the new
      `respond_to_io_surface` ledger row).
      Iterations 45-... (2026-11-19/20) then worked the immutable-String mutation
      family and the String/frozen rungs (phases n5d-n7), and the loop STOPPED on
      2026-11-20 with `.agent-loop/STOP`: iteration 17's reconciliation turn
      committed phase n7 (`b4c2f986b`) and the driver was terminated before
      another iteration started. The stop turn fixed the overdue bookkeeping --
      `test/crystal_corpus_baseline.txt` is re-baselined in place from run
      `20261120-054418` (1,991 -> **2,150 PASS**, 170 status rows, 0 regressions)
      and the two owed DIFF rows (`test_gc_root_fixed_param_arg`, boxed-slot,
      structural; `test_array_concat_typed_nil_operand`, nil-extension,
      structural) are added, leaving the inventory clean at 34 rows (0 fixable).
      HEAD reads **PASS 2,151 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED
      6,865**.

- [x] **M2 — zero `fixable` rows in `test/crystal_diff_inventory.tsv`.**
      Completed 2026-10-26 (iteration 41). Every fixable row was either made
      PASS or reclassified with a measured reason in `BLOCKERS.md`; the last
      two (`test_at_exit_returns_proc`, `test_send_setter_returns_method_value`)
      became PASS at iterations 37–38 and their rows were removed when run
      `20261025-222042` was adopted. The inventory now has 74 rows, all
      `structural` (56) or `environmental` (18). The families that started
      fixable — core-semantics (13), error-message-text (4), string-range (3),
      string-faces (2), printf-unsupported (2) and the six singletons — are
      closed or parked with a written reason. Reclassification was only used
      when a measured prototype showed the row needs a value-model or
      representation change.

- [ ] **M3 — zero BUILDFAIL rows (393 at M3 start; 304 at the 969 baseline;
      342 expected at iteration 232 (1,099 PASS) — the tail is type-model
      work, and iterations 231-232 converted seven build errors (`end[...]`,
      widened-hash merge) into named refusals; 353 expected at iteration 215 (1,082 PASS) — 38 of
      them were programs a
      recent rung unblocked into a build error; iterations 214–215 turned five
      of those into PASSes and three into named refusals;
      309 expected after iteration 154 (975 PASS) — one-class hash value unbox (83), the
      File class surface (84), `Hash#sum` (85), the sum block fold (86), name
      spellings (87), Range#take/infinite size (88), one-sided Range queries
      (89), boxed symbol folds / delete blocks / `flatten!` (90),
      `map!`/`collect!` onto a boxed array (91), `Array#fill` start coercion
      (92), Range#min(n)/max(n) (93), the `to_sym` refusal (94) and the IO
      outbuf/`winsize` refusals (95), `take` on a line enumerator (96), Math
      argument coercion (97), `Math.lgamma` (98), Time constructor validation
      (100), its argument coercion (102), non-Time comparison (103) and the
      `Time.parse` refusal (105), the `each_pair` alias (106) and its union
      refusal (107) and the `Regexp.union` refusal (108), the `ARGF#filename`
      refusal (208, which converts a BUILDFAIL to an honest refusal) and the
      `collect`/`collect!` aliases (209, one REFUSED→BUILDFAIL whose next
      obstacle is `sum` over an `Array(T | Nil)`), the `ARGF#filename`-style
      honesty fixes of 210–211, and the non-UTF-8 literal escaping of 212 (one
      REFUSED→BUILDFAIL on a poly `to_h`/`merge` union)).**
      Each one is translated correctly, or refused by name at the Ruby line.
      Use `scripts/crystal_buildfail_survey.sh <corpus-run-dir>` to work the
      clusters from largest to smallest; a cluster's size is an upper bound on
      the PASS gain. The survey is a long tail — the largest first-error cluster
      is 4 programs and 306 of the 389 are singletons — so the unit of work is
      a rung that moves a whole error family (poly/nil boundary, helper type
      expressions, block-call receivers), not one test.
      Iteration 821 lands `Regexp.escape`/`Regexp.quote` through a gated
      `sp_re_escape` built from CRuby's measured table (2 REFUSED→PASS:
      `test_poly_local_is_a_string_narrow_in_tail_if`,
      `test_regexp_escape_control`), plus one REFUSED→BUILDFAIL exposure at a
      mixed-literal element in CALL-ARGUMENT position; the same turn fixes two
      pointer typos that GCC 16 refuses to compile.
      Iteration 822 closes that exposure's cast: a mixed-literal element read
      in CALL-ARGUMENT position is cast when the array cannot escape
      (`test_polyarray_insert_delete_at` BUILDFAIL→PASS), and the nix build's
      missing libcrypt search path is repaired through the machine-local
      `local.mk`.
      Iteration 823 lands `Regexp.new(pattern, options)` with Ruby's option
      bits (`Regexp::IGNORECASE|EXTENDED|MULTILINE`) through a gated
      `sp_regexp_new` helper: 3 REFUSED→PASS (`test_issue_3055`,
      `test_regexp_many_character_classes`,
      `test_regexp_new_options_string`), one REFUSED→BUILDFAIL exposure at
      `Regexp.new(regexp)` source copying.
      Iteration 824 closes it: `Regexp.new(regexp)` copies the source and
      flags through a single-evaluation temp (`test_regexp_new_from_regexp_source`
      and `test_regexp_compile_regexp` BUILDFAIL→PASS), and `Regexp#casefold?`
      maps to `options.ignore_case?`.
      Iteration 825 accepts a nilable/union pattern for `Regexp.new`
      (`test_regexp_new_options_arg` REFUSED→PASS) through `String?` and generic
      helper overloads with Ruby's TypeError text, and reads the options
      argument nil-tolerantly (a missing Hash key is nil).
      Iteration 826 restores the baseline the full run regressed: iteration
      806's `Math.lgamma` negative-pole override was wrong (CRuby answers sign
      +1 at -1.0/-2.0/…, -1 only at -0.0), so both arms emit
      `sp_lgamma_sign(<argument>)` again and `test_issue_3016` /
      `test_issue_3116` are PASS.
      Iteration 827 lands Regexp introspection: `Regexp.linear_time?` (a
      backreference scanner) plus `Regexp#encoding`/`#fixed_encoding?` through
      a small `SpEncoding` value — 2 REFUSED→PASS
      (`test_regexp_linear_time_value`, `test_regexp_encoding_introspection`).
      Iteration 828 gives a regexp literal's encoding modifier Ruby's option
      bits: `Regexp::FIXEDENCODING`/`NOENCODING` are `16`/`32`,
      `cr_re_literal_enc_bits` maps the literal's Prism flags (and a non-ASCII
      source) to those bits, `.options` ORs them in, `#fixed_encoding?` folds
      to a static Bool and `#encoding` names the modifier (`US-ASCII` for
      `/n`, `EUC-JP`, `Windows-31J`, `UTF-8`) —
      `test_regexp_literal_encoding_options` BUILDFAIL→**PASS**, manifest
      delta exactly 2 programs (the other holds PASS), no regression; counts
      at HEAD **PASS 1,742 / DIFF 32 / BUILDFAIL 200 / REFUSED 7,183**.
      Iteration 829 begins the `MatchData | Nil` chain: a USER method whose
      statement tail is a `match` call answers `MatchData | Nil`, so a receiver
      read asserts `.not_nil!` (`cr_call_tail_is_match`), and the gated
      `sp_to_i_any` block gains an `SpValue` unboxing arm —
      `test_poly_match_interp_pattern_user_claimed` BUILDFAIL→**PASS**, with
      the direct-`match` sibling left a BUILDFAIL until Ruby's negative-limit
      split rule lands; manifest delta exactly 10 programs, the target the only
      transition; counts at HEAD **PASS 1,743 / DIFF 32 / BUILDFAIL 199 /
      REFUSED 7,183**.
      Iteration 830 ports Ruby's regexp split (`sp_re_split_limit`'s zero-width
      rule, capture splicing and limit handling) into the gated
      `sp_regex_split` helper and widens `cr_call_maybe_matchdata` to a direct
      builtin `match` call —
      `test_regexp_empty_iteration_capture` BUILDFAIL→**PASS**; manifest delta
      exactly 22 programs, the target the only transition (20 PASS and 2
      BUILDFAILs held); counts at HEAD **PASS 1,744 / DIFF 32 / BUILDFAIL 198 /
      REFUSED 7,183**.
      Iteration 831 models `Regexp.last_match` with a gated per-program backref
      slot (`module SpLM`; `=~`/`match` record into it, the calls read
      `get`/`index`/`name` with Ruby's IndexError for an unknown name) and adds
      `MatchData#match`/`#match_length` by group name —
      `test_regexp_last_match_capture`, `test_last_match_named_group` and
      `test_matchdata_match_by_name` REFUSED→**PASS**; manifest delta exactly
      3 programs (1976 → 1979 emitted); counts at HEAD **PASS 1,747 / DIFF 32 /
      BUILDFAIL 198 / REFUSED 7,180**.
      Iteration 832 claims the `$~[n]` INDEX READ through the same SpLM slot,
      gated on the direct parent being a `[]` call and on the program having no
      unmodelled backref producer (gsub/sub/scan) — two REFUSED→**PASS**
      (`test_fused_window_with_index_operands`, `test_matchdata_whole_match`)
      with two recorded REFUSED→BUILDFAIL exposures, manifest delta exactly 4
      programs; counts at HEAD **PASS 1,749 / DIFF 32 / BUILDFAIL 200 /
      REFUSED 7,176**.
      Iteration 833 gives Ruby's group-name rule to PCRE2: a `(?<a'b>…)`
      declaration (and its `\k` backreference) is sanitized in the emitted
      pattern, the run-time `sp_md_name` applies the same map, and `sp_len_any`
      answers `MatchData#size`/`length` with Ruby's named-group-only count —
      `test_regexp_quoted_named_group` BUILDFAIL→**PASS**; manifest delta 61
      programs (the helper-block users), the target the only transition;
      counts at HEAD **PASS 1,750 / DIFF 32 / BUILDFAIL 199 / REFUSED 7,176**.
      Iteration 834 lands `start_with?` with Regexp/mixed candidates on a
      mutable SpStr, Symbol or poly receiver through gated `SpLM` prefix helpers
      (a Regexp candidate anchors at the start and records `$~`; String
      candidates leave it alone; other kinds raise Ruby's TypeError), gated so a
      program method of the name keeps its dispatch —
      `test_boxed_start_with_regexp` BUILDFAIL→**PASS**, manifest delta 3
      programs (both others hold PASS); counts at HEAD **PASS 1,751 / DIFF 32 /
      BUILDFAIL 198 / REFUSED 7,176**.
      Iteration 835 reads `$1`..`$n` and `$&`/`` $` ``/`$'`/`$+` from the same
      SpLM slot (with `SpLM.pre`/`post`/`plus`), refusing a backref read when
      the program has an unrecorded producer (gsub/sub/scan OR a regexp
      case/when, which was a measured REFUSED→DIFF without the gate) — two
      REFUSED→**PASS** (`test_back_ref`, `test_regex_backref_oob_nil`); manifest
      delta 11 programs, the ledger's `$&` refusal promoted to `expect_agree`;
      counts at HEAD **PASS 1,753 / DIFF 32 / BUILDFAIL 198 / REFUSED 7,174**.
      Iteration 836 adds Ruby's gated `MatchData#inspect` (printed `$~`/last_match,
      named-group-only rule), dynamic `start_with?` candidates through
      `SpLM.sw_dyn`/`ew_dyn`, TY_STRING receivers for the mixed shapes, and `!~`
      as an unmodelled producer — `test_start_with_regexp_later_match` and
      `test_regexp_new_literal` REFUSED→**PASS**, one recorded
      REFUSED→BUILDFAIL exposure; manifest delta 22 programs; counts at HEAD
      **PASS 1,755 / DIFF 32 / BUILDFAIL 199 / REFUSED 7,171**.
      Iteration 837 adopts the driver's full run `20261109-211125`:
      **1,749 PASS / DIFF 32 / BUILDFAIL 200 / REFUSED 7,176** at the
      iteration-832 HEAD, 0 regressions against the 1,726 baseline, its 25
      transitions exactly the forward steps 817–832; the baseline is
      re-baselined in place and HEAD (with 833–836) reads **PASS 1,755 / DIFF
      32 / BUILDFAIL 199 / REFUSED 7,171** for the next run to confirm.
      Iteration 838 gives `[]`/`slice` on a maybe-String union (and Symbol)
      receiver a runtime-kind helper (`sp_strx_index`/`sp_strx_str`/
      `sp_strx_match`, a Regexp key records `$~`), gated so a program's own `[]`
      keeps its method — `test_boxed_string_regexp_index` REFUSED→**PASS**;
      manifest delta 35 programs, the only transitions this gain and 834's;
      counts at HEAD **PASS 1,756 / DIFF 32 / BUILDFAIL 198 / REFUSED 7,171**.
      Iteration 839 records `Regexp#===`: a regexp `case ... when` (subject
      bound once, conditions lowered to a begin/if-elsif chain) and an explicit
      `re === x` go through `SpLM.case_eq` (Symbol matches, other kinds answer
      false and clear `$~`), and `$~.nil?` is claimed —
      `test_case_when_dynamic_regexp` and
      `test_issue_3301_case_regex_last_match` REFUSED→**PASS**; manifest delta 6
      programs, all PASS; counts at HEAD **PASS 1,758 / DIFF 32 / BUILDFAIL 198
      / REFUSED 7,169**.
      Iteration 840 adopts the driver's full run `20261109-221525`:
      **1,755 PASS / DIFF 32 / BUILDFAIL 199 / REFUSED 7,171** at the
      iteration-836 HEAD, 0 regressions against the 1,749 baseline, its 7
      transitions exactly the forward steps 833–836; the baseline is
      re-baselined in place and HEAD (with 838–839) reads **PASS 1,758 / DIFF
      32 / BUILDFAIL 198 / REFUSED 7,169** for the next run to confirm.
      Iteration 841 measures the gsub/sub backref producer family and lands no
      source change: a Ruby-faithful Hash-replacement helper (Crystal keeps the
      matched text on a key miss where Ruby substitutes ""), a run-time `match`
      dispatch for a String-or-Regexp receiver, and a per-scope backref slot are
      needed together; the three partial spellings tried each turned a REFUSED
      program into a build error or a wrong answer, so they were reverted.
      Counts unchanged at **PASS 1,758 / DIFF 32 / BUILDFAIL 198 / REFUSED
      7,169**.
      Iteration 842 lands the first piece of that family: a gated
      `sp_gsub_hash` implementing Ruby's Hash-replacement rule (a key miss
      substitutes ""), with the backref recorded at the last (gsub) or first
      (sub) match — `test_sub_gsub_hash_any_values` REFUSED→**PASS**; manifest
      delta 2 programs (the other holds PASS); counts at HEAD **PASS 1,759 /
      DIFF 32 / BUILDFAIL 198 / REFUSED 7,168**.
      Iteration 843 answers the MatchData face of `$~`: `pre_match`/`post_match`
      through `SpLM.pre`/`SpLM.post` and `to_s` as the whole match, gated on
      `match_in_method` so a program whose methods match keeps its refusal —
      `test_match_tilde_pre_post` REFUSED→**PASS**; manifest delta exactly 1
      program; counts at HEAD **PASS 1,760 / DIFF 32 / BUILDFAIL 198 / REFUSED
      7,167**.
      Iteration 844 makes the backref slot PER FRAME: the gated `SpLM` module
      keeps one slot per emitted scope and every site selects its frame
      (`SpLM.at(sid)`), so a callee's match no longer clobbers its caller's
      `$~`/`$1` — `test_regex_globals_saved_frame_gc` REFUSED→**PASS**; manifest
      delta 61 programs, the only transition that gain; counts at HEAD **PASS
      1,761 / DIFF 32 / BUILDFAIL 198 / REFUSED 7,166**.
      Iteration 845 treats a MatchData read inside a print argument's
      array/hash literal as nil-tolerant (`m.not_nil![i]?`, Ruby's nil for an
      unmatched group) and adds `$~.size`/`.length` through `SpLM.size` (Ruby's
      named-group-only count) — `test_regexp_matchdata_caps` REFUSED→**PASS**;
      manifest delta 2 programs; counts at HEAD **PASS 1,762 / DIFF 32 /
      BUILDFAIL 198 / REFUSED 7,165**.
      Iteration 846 adopts the driver's full run `20261109-233142`:
      **1,759 PASS / DIFF 32 / BUILDFAIL 198 / REFUSED 7,168** at the
      iteration-842 HEAD, 0 regressions against the 1,755 baseline, its 4
      transitions exactly the forward steps 838–842; the baseline is
      re-baselined in place and HEAD (with 843–845) reads **PASS 1,762 / DIFF
      32 / BUILDFAIL 198 / REFUSED 7,165** for the next run to confirm.
      Iteration 847 lands the named-capture surface: `str[regexp, name]`,
      `str.slice(regexp, name)`, `m[name]` and `/(?<w>…)/ =~ s` (MatchWriteNode)
      follow Ruby's IndexError/nil rules, with the INT group-index form limited
      to non-definite-String receivers — two REFUSED→**PASS**
      (`test_regexp_unknown_group_name`,
      `test_boxed_regexp_named_capture_index`) and one BUILDFAIL→REFUSED
      improvement; manifest delta 28 programs (23 PASS, 4 BUILDFAILs held);
      counts at HEAD **PASS 1,764 / DIFF 32 / BUILDFAIL 197 / REFUSED 7,164**.
      Iteration 848 implements the static classifications of `defined?` (an
      assignment, a local/ivar/cvar, `$!`/`$~`, `$&`/`$n` from the slot, a
      written global, a builtin/program bare call, a Module method in a class
      context, expression forms with the array-literal constant check, and
      `__FILE__`): five REFUSED→**PASS**
      (`test_defined_classification`, `test_defined_globals_methods`,
      `test_value_obj_boxing_clamp`,
      `test_anon_superclass_reflection_unreached`,
      `test_boxed_nil_string_identity`) with two recorded REFUSED→BUILDFAIL
      exposures; manifest delta 7 programs; counts at HEAD **PASS 1,769 / DIFF
      32 / BUILDFAIL 199 / REFUSED 7,157**.
      Iteration 849 retires one of those exposures: a MatchWriteNode's target
      local is registered as nilable unless every read of it is nil-safe, so a
      receiver read asserts (Ruby's NoMethodError on nil) while a print keeps
      the nil — `test_regexp_named_capture_match` BUILDFAIL→**PASS**; manifest
      delta exactly 1 program; counts at HEAD **PASS 1,770 / DIFF 32 /
      BUILDFAIL 198 / REFUSED 7,157**.
      Iteration 850 completes the nil-flow half: a single-argument
      `String#[Regexp]` read is nilable when it is a print argument or the
      enclosing method's TAIL (so a miss answers nil, not a raise), and the
      INTEGER group-index pair form is claimed on a definite String receiver
      again — `test_string_aref_regexp_value` BUILDFAIL→**PASS**; manifest delta
      3 programs; counts at HEAD **PASS 1,771 / DIFF 32 / BUILDFAIL 197 /
      REFUSED 7,157**.
      Iteration 851 adopts the driver's full run `20261110-004539`:
      **1,764 PASS / DIFF 32 / BUILDFAIL 197 / REFUSED 7,164** at the
      iteration-847 HEAD, 0 regressions against the 1,759 baseline, its 6
      transitions exactly the forward steps 843–847; the baseline is
      re-baselined in place and HEAD (with 848–850) reads **PASS 1,771 / DIFF
      32 / BUILDFAIL 197 / REFUSED 7,157** for the next run to confirm.
      Iteration 852 re-measures the frontier after the backref ring closed and
      lands no source change: the class_eval nested-text failure is in the
      analyzer's graft, the `copy_from` cluster is the nil-extension element
      model, `String#chars` on a union needs the emitted-union member list, Dir
      reads need Dir position/fileno modelling, and a top-level ivar needs an
      order proof. The first four are recorded in BLOCKERS with their unblock
      experiments; counts unchanged at **PASS 1,771 / DIFF 32 / BUILDFAIL 197 /
      REFUSED 7,157**.
      Iteration 853 lands the first of those: the `String#chars` union branch
      also accepts a destructured block parameter (`cr_local_is_splat_param`),
      emitting `sp_chars_any` — `test_issue_2909` BUILDFAIL→**PASS**; manifest
      delta 3 programs (one PASS and one BUILDFAIL held); counts at HEAD **PASS
      1,772 / DIFF 32 / BUILDFAIL 196 / REFUSED 7,157**.
      Iteration 854 measures the String-transform-on-a-union family and lands no
      source change: Crystal's String has no `swapcase`/`chop`/`tr_s` (a
      name-keyed dispatch cannot cover those spellings, and `center`/`delete`
      need their own arities), and teaching `cr_value_emitted_union` an IfNode
      arm regressed `test_identity_conditional_poly_arms` PASS→REFUSED, so both
      spellings were reverted. Counts unchanged at **PASS 1,772 / DIFF 32 /
      BUILDFAIL 196 / REFUSED 7,157**.
      Iteration 855 adopts the driver's full run `20261110-014143`:
      **1,771 PASS / DIFF 32 / BUILDFAIL 198 / REFUSED 7,156** at the
      iteration-850 HEAD, 0 regressions against the 1,764 baseline, its 8
      transitions exactly the forward steps 848–850; the baseline is
      re-baselined in place and HEAD (with 853) reads **PASS 1,772 / DIFF 32 /
      BUILDFAIL 197 / REFUSED 7,156** for the next run to confirm.
      Iteration 857 closes iteration 848's remaining exposure: a class-body
      constant whose value reads a local (`class_eval "t2 = t + 1; class_eval
      'T3 = t2 + t'"`) is emitted at its own position instead of hoisted into
      the declaration block, and a class carrying one emits its detached
      body statements' locals as type-annotated class variables (Crystal's
      constant initializer names no local, but does accept a class variable) —
      `test_class_eval_text_nested` BUILDFAIL→**PASS** with a one-program
      manifest delta, so the next run should read **PASS 1,773 / DIFF 32 /
      BUILDFAIL 196 / REFUSED 7,156**.
      Iteration 858 fixes the constant-alias receiver for a NESTED class: the
      analyzer's alias rewrite names the class by its registered LEAF
      (`A = M::N` made `A.foo` read `N`), and the emitter's constant-read arm
      only re-pathed collision-renamed (`__`) classes, so `N` named nothing at
      top level. Any class read by a leaf with an `enclosing_class` now emits
      its full path — `test_const_alias_method_call` and
      `test_const_alias_path_receiver` BUILDFAIL→**PASS** over a 9-program
      manifest delta (no regression), so the next run should read **PASS 1,775
      / DIFF 32 / BUILDFAIL 194 / REFUSED 7,156**.
      Iteration 859 adopts the driver's full run `20261110-023417`:
      **1,775 PASS / DIFF 32 / BUILDFAIL 194 / REFUSED 7,156** at the
      iteration-858 HEAD, 0 regressions against the 1,771 baseline, its 4
      transitions exactly the forward steps 853, 857 and 858; the baseline is
      re-baselined in place and HEAD equals the adopted run.
      Iteration 860 emits a type declared at a path OUTSIDE its lexical body with
      its ABSOLUTE Crystal name (`cr_emit_class` knows its own type via
      `self_ci`): `class Object::Receipt` inside `module Shop` and
      `class Point::Marker` inside `module Geo` were written inside the lexical
      body while every use spelled their registered path —
      `test_compact_path_object_parent`, `test_compact_path_class_new_parent`
      and `test_compact_path_ancestor_parent` BUILDFAIL→**PASS** over a
      4-program manifest delta (no regression), so the next run should read
      **PASS 1,778 / DIFF 32 / BUILDFAIL 191 / REFUSED 7,156**.
      Iteration 861 answers `Encoding::UTF_8`/`US_ASCII`/`BINARY` (and the other
      exact Ruby members) with the existing `SpEncoding` value, suppressed when
      the lexical scope nests its own type whose LEAF is `Encoding` (the nested
      declarations register flattened, `Foo__Encoding`) —
      `test_builtin_const_path_beside_nested_namesake` BUILDFAIL→**PASS** over a
      2-program manifest delta (the other moved to `Integer#chr(encoding)` and
      held), so the next run should read **PASS 1,779 / DIFF 32 / BUILDFAIL 190
      / REFUSED 7,156**.
      Iteration 862 then answers `Integer#chr(encoding)`: Crystal's `Int#chr`
      takes no argument and answers a Char, while Ruby answers a String in the
      named encoding, so a one-argument `chr` on an Integer/poly/unknown
      receiver whose argument names UTF-8 or US-ASCII emits the gated
      `sp_int_chr_enc`, which also reproduces Ruby's three RangeError texts
      (probed) — `test_poly_int_chr_encoding` BUILDFAIL→**PASS** with a
      one-program manifest delta, so the next run should read **PASS 1,780 /
      DIFF 32 / BUILDFAIL 189 / REFUSED 7,156**.
      Iteration 863 fixes the same-leaf compact-path family: the resolution block
      looked a path's class up by LEAF (finding the top-level `Foo`), a flattened
      class leaf (`P__Foo`) was spelled `P::P__Foo`, and a bare flattened
      constant read inside an ABSOLUTE type header named nothing — now the path
      is first resolved as a whole, a flattened class leaf takes its own emitted
      name, and `cr_const_owner_of` spells `<owner>::<name>`. That is 2 gains
      (`test_compact_class_path_same_leaf`,
      `test_const_lookup_ancestors_on_collision`) over a 4-program manifest
      delta (the other two held PASS), so the next run should read **PASS 1,782 /
      DIFF 32 / BUILDFAIL 187 / REFUSED 7,156**.
      Iteration 864 adopts the driver's full run `20261110-032757`:
      **1,782 PASS / DIFF 32 / BUILDFAIL 187 / REFUSED 7,156** at the
      iteration-863 HEAD, 0 regressions against the 1,775 baseline, its 7
      transitions exactly the forward steps 860–863; the baseline is
      re-baselined in place and HEAD equals the adopted run.
      Iteration 865 answers a user reader on a bare-rescued exception: a bare
      `rescue => v` binds Crystal's catch-all `Exception`, so the iteration-793
      per-class `case` arm now also accepts an object-typed receiver whose class
      is a user exception class, and its method test counts `attr_reader` names
      — `test_rescue_module_bare_reader` BUILDFAIL→**PASS** over a 9-program
      manifest delta (the other 8 held PASS), so the next run should read
      **PASS 1,783 / DIFF 32 / BUILDFAIL 186 / REFUSED 7,156**.
      Iteration 866 closes three nil-boundary spellings of
      `test_nil_hash_param_boxed_as_nil`: a POLY index-read receiver that is not
      boxed is asserted before a `[]?` read (Ruby raises on nil), a Hash read
      that is the tail of a user `[]` method takes `[]?` (scoped to `[]` after a
      broader rule regressed three PASSes), and the unconditional prelude gains
      nullable `sp_or`/`sp_and` overloads for `recv[k] ||= v` on a user `[]`.
      That is 1 gain over a WHOLE-CORPUS re-emission (the prelude is
      unconditional, 2,003 emitted programs) with a 42-program subset showing no
      PASS regression, so the NEXT FULL RUN must re-baseline and should read
      **PASS 1,784 / DIFF 32 / BUILDFAIL 185 / REFUSED 7,156**.
      Iteration 867 fixes Ruby's function-scoped rescue binding: a clause variable
      read outside its clause is declared `name = nil` before the begin (Crystal
      keeps the clause's own binding assigning that local; probe-verified), which
      removes the "read before assignment" build error over a 58-program
      manifest delta (all re-run, no PASS regression and no status change). The
      target now stops on Crystal's always-nil `Exception#cause` — Ruby's cause
      chain is the measured next rung. The next full run re-baselines for both
      this step and iteration 866.
      Iteration 868 lands that chain: a `cr_mentions_cause` pre-pass gates a
      `SpCause` slot, `Exception#sp_cause`, `sp_raise` (Ruby's rule: the handled
      exception unless it IS the object or one is set) and `sp_exc_cause`; every
      Kernel raise arm (and `cr_emit_raise_class_value`) routes through
      `sp_raise`, each rescue clause sets/restores the slot in an `ensure`,
      `cause` reads go through the helper, and the 867 hoist binds a temp that
      assigns the outer local (Crystal's clause binding does not assign it in the
      outer-rescue shape). `test_exception_reraise_not_own_cause`
      BUILDFAIL→**PASS** and `test_exception_cause_safe_nav_message_override`
      REFUSED→**PASS** over a 60-program manifest delta (all re-run, no PASS
      regression), so the next run should read **PASS 1,786 / DIFF 32 /
      BUILDFAIL 184 / REFUSED 7,154** (2,004 emitted). The driver's delta run
      `20261110-043700` (at the 868 HEAD) is then ADOPTED: **1,786 PASS / DIFF
      32 / EXITDIFF 2 / BUILDFAIL 184 / REFUSED 7,155**, 0 regressions against
      the 1,782 baseline, its four transitions exactly iterations 865–868 (three
      BUILDFAIL→PASS and one REFUSED→PASS); the baseline is re-baselined in
      place and the 32-row inventory (26 structural, 6 environmental) is
      unchanged. HEAD equals the adopted run. Iteration 870 gives
      `Struct#to_h`'s BLOCK form Ruby's pair semantics: the synthesized method
      takes no block, so the call now emits the struct's own
      `[{:x, __t.x}, …].to_h { |__p| begin; k, v = __p; {e0, e1}; end }` (receiver
      in a temp, a two-element array-literal tail required) —
      `test_struct_to_h_block` and `test_struct_to_h_block_key`
      BUILDFAIL→**PASS** over a two-program manifest delta, 0 regressions, so the
      next adoption should read **PASS 1,788 / DIFF 32 / BUILDFAIL 182 /
      REFUSED 7,155**. Iteration 871 adds Struct's own iterators: `each` (block
      form, through `to_a`, answering the receiver) and `each_pair` (a
      two-parameter block over `{:sym, value}` Tuples, one parameter and the
      blockless form over `[:sym, value]` Arrays), with a blockless `each` and a
      breaking block named refusals — `test_struct_member_iterator_names`
      BUILDFAIL→**PASS** over a one-program manifest delta, 0 regressions, so the
      next adoption should read **PASS 1,789 / DIFF 32 / BUILDFAIL 181 /
      REFUSED 7,155**. Iteration 872 gives `instance_eval`/`instance_exec` Ruby's
      rebinding: a `CrGen.self_subst` spelling (used by the `NK_SelfNode` arm)
      carries the receiver's temp through the block body, with an
      `instance_exec` argument lambda typed from the analyzer, and an
      ivar-reading block refused by name — `test_issue_2956`
      BUILDFAIL→**PASS** over a one-program manifest delta, 0 regressions, so the
      next adoption should read **PASS 1,790 / DIFF 32 / BUILDFAIL 180 /
      REFUSED 7,155**. Iteration 873 lands `File#chown(nil, nil)` (Ruby passes
      `-1` for each nil and answers 0; Crystal takes Ints and answers Nil) —
      `test_issue_3104` BUILDFAIL→**PASS** over a one-program manifest delta, 0
      regressions, so the next adoption should read **PASS 1,791 / DIFF 32 /
      BUILDFAIL 179 / REFUSED 7,155**. Two slices of the nil-extension family
      were measured and reverted the same turn (a fresh-literal `concat` box,
      and the `String`/`SpStr` grapheme reopen, which needs the poly
      `each_char` else-arm first). Iteration 874 lands that else-arm: the poly
      block form of `each_char`/`each_byte`/`each_line`/`each_grapheme_cluster`
      now runs the receiver's OWN method (a run-time String / mutable-String /
      `responds_to?` dispatch, probed over a String, an emitted union and a
      user class), and `each_grapheme_cluster` joins the arm —
      `test_poly_string_iter_user_owns_name` BUILDFAIL→**PASS** over a
      four-program manifest delta, 0 regressions, so the next adoption should
      read **PASS 1,792 / DIFF 32 / BUILDFAIL 178 / REFUSED 7,155**. The
      driver's delta run `20261110-082246` (at the 873 HEAD) is then ADOPTED:
      **1,791 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 179 / REFUSED 7,155**,
      0 regressions against the 1,786 baseline, its five transitions exactly
      iterations 870–873 (all BUILDFAIL→PASS); the baseline is re-baselined in
      place and the 32-row inventory is unchanged. Iteration 874 landed after
      the run, so HEAD reads that **1,792** line. Iteration 876 gives
      `exit(<union status>)` Ruby's rule (an Integer exits with it, true with 0,
      false with 1, anything else raises Ruby's TypeError): a POLY/UNKNOWN
      status goes through the gated `sp_exit_status` —
      `test_exit_poly_status` BUILDFAIL→**PASS** over a one-program manifest
      delta, 0 regressions, so the next adoption should read **PASS 1,793 /
      DIFF 32 / BUILDFAIL 177 / REFUSED 7,155**. Iteration 877 routes a
      DEFINITE-String `each_char` block form through the same `_iter` helper
      (the analyzer maps Ruby's `grapheme_clusters`/`each_grapheme_cluster` onto
      chars/each_char), with a pre-scan that keeps a reopened `class String` and
      a block whose parameter escapes to a user object refused by name —
      `test_grapheme_clusters_alias`, `test_isa_narrow` and
      `test_string_each_char_returns_self` REFUSED→**PASS** over a three-program
      manifest delta, 0 regressions, so the next adoption should read
      **PASS 1,796 / DIFF 32 / BUILDFAIL 177 / REFUSED 7,152**. Iteration 878
      handles `chunk_while`/`slice_when` on a POLY receiver whose call site
      passes a nil union member (`runs(pick(1))`): the receiver is bound once and
      Ruby's NoMethodError is raised for nil, skipping safe-navigation calls
      (the first version swallowed `.try` and was reverted to `nt_safe_nav`)
      — `test_safe_nav_chunk_family` BUILDFAIL→**PASS** over a one-program
      manifest delta, 0 regressions, so the next adoption should read
      **PASS 1,797 / DIFF 32 / BUILDFAIL 176 / REFUSED 7,152**. Iteration 879
      adopts the driver's FULL run `20261110-091117`, taken at the 878 HEAD:
      **1,797 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 176 / REFUSED 7,152**
      (0 regressions against the 1,791 baseline), its six transitions exactly
      iterations 874 and 876–878; the baseline is re-baselined in place and HEAD
      equals the adopted run. Iteration 880 lands the fresh-array widening
      family: a receiver nothing else holds (a literal, a method's value, or a
      value a builtin just built) that a FOREIGN element joins is copied into
      the boxed carrier (`uses_widen_boxed`: `sp_boxed_arr`, `sp_concat_boxed`,
      `sp_concat_boxed_n`, `sp_push_boxed`, `sp_unshift_boxed`,
      `sp_insert_boxed`), decided by element tokens and gated on
      `cr_recv_is_fresh_array` — `test_concat_value_unheld_receiver`
      BUILDFAIL→**PASS** over a three-program manifest delta (the two other
      baselined PASSes re-ran and held), so the next adoption should read
      **PASS 1,798 / DIFF 32 / BUILDFAIL 175 / REFUSED 7,152**. Iteration 881
      opens the mutable-String shared handle model with its `each_line` slice:
      a String-iterator block whose single parameter is handed to a call on a
      USER OBJECT (`cr_block_escapes_param`) now yields a FRESH mutable `SpStr`
      per value through the gated `sp_each_char_mut`/`sp_each_line_mut` helpers
      (`uses_str_iter_mut`), and `cr_scan_is_spstr` answers that read as a
      mutable String (`cr_read_is_escaping_str_iter_param`), so the callee's
      parameter is emitted `String | SpStr` — `test/each_line_param_shared_handle`
      REFUSED→**PASS** over an exactly-one-program manifest delta (a reopened
      `class String` and a used-position `break` keep their named refusals), so
      the next adoption should read **PASS 1,799 / DIFF 32 / BUILDFAIL 175 /
      REFUSED 7,151**. Iteration 882 gives a Struct its Enumerable surface: the
      analyzer models `each`/`each_pair`/`each_with_index` on a Struct
      (`synth_struct_each`) but the emitted class had none, because
      `cr_emit_class` walks the class body's AST and a synthesized def never
      appears there — so a UNION receiver (`[pt, [10, 20]]`) could not call
      `each`, and a block `each_with_index` was a build error. A pure Struct now
      emits `include Enumerable(<member union>)`, `def each(&)`, a no-block
      `def each : Enumerator(<union>)` and
      `def each_with_index : Enumerator(Tuple(<union>, Int32))` (Crystal
      overloads on block presence, so the blockless forms answer the runtime
      materialized Enumerator as Ruby's do), gated off a member named after any
      Enumerable method and off a Struct ancestor; the blockless-`each`
      `__enum_to_a` bridge is answered as `(recv).to_a` and refused when the
      value only reaches `next`/`peek`/`rewind` —
      `test_poly_each_struct_reaches` BUILDFAIL→**PASS** over a 50-program
      manifest delta (all `Struct.new` programs; all 451 re-run), with one
      recorded REFUSED→BUILDFAIL exposure
      (`test_struct_each_with_index_blockless`, whose next seam is the STORED
      blockless pair enumerator's `.next`), so the next adoption should read
      **PASS 1,800 / DIFF 32 / BUILDFAIL 176 / REFUSED 7,150**.
      Iteration 883 closes that seam: the blockless `each_with_index` arm split
      on `g->cur_ctx.value && !chain_recv` like `cr_emit_with_index_chain`, so
      a STORED value is the runtime `Enumerator`
      (`Enumerator.new(... each_with_index.map { |e, i| [e, i.to_i64] }.to_a)`,
      next/peek/rewind and the whole-pair size) while a chain keeps the Array
      materialization; the Struct shape reaches the same arm through the
      analyzer's `pr.to_a().each_with_index` rewrite. Manifest delta is exactly
      the target, `test_struct_each_with_index_blockless` REFUSED→**PASS** over
      a 143-program `each_with_index`/enumerator/with_index subset with no other
      transition, so the next adoption should read **PASS 1,801 / DIFF 32 /
      BUILDFAIL 175 / REFUSED 7,149**.
      Iteration 884 lands the array half of the mixed-kind container STORE
      cluster: `cr_scan_array_store_boxing` boxes a FRESH array literal argument
      whose callee stores a value of another kind into it (`h[i] = v`, the value
      resolving to a callee parameter whose call-site type matches no element),
      because Ruby widens the container in place and a typed `Array(Int64)#[]=`
      refuses the String — the manifest delta is exactly
      `test_array_aset_boxed_index_widens`, which goes BUILDFAIL→**PASS** over a
      7-program `*aset*`/store/push subset with no other transition, so the next
      adoption should read **PASS 1,802 / DIFF 32 / BUILDFAIL 174 / REFUSED
      7,149**. The HASH twin was measured the same turn and deferred: hand-boxing
      only the inner `:attrs` literal still fails `undefined method '[]=' for
      Symbol`, since the store's receiver is a `Symbol | Hash(SpValue,
      SpValue)` union and the generic fall-through compiles for the whole union
      — that slice needs the parked boxed-container model.
      Iteration 885 lands the nilable-parameter model the frontier named: a
      maybe-nil CALL argument at a parameter the emitter spells with a definite
      type now asserts at the call (`cr_arg_needs_nn` →
      `(maybe_string(true)).not_nil!`), while one whose body nil-TESTS the value
      is widened to `T?` by `cr_scan_nilable_params` (the rule the seedless fold
      already used) — that is 2 BUILDFAIL→**PASS**
      (`test_issue_3211`, `test_nil_typed_arg_object_param`) over an 11-program
      manifest delta (eight baselined PASSes held, the pre-existing DIFF
      `test_paren_def_body_versions` unchanged), so the next adoption should
      read **PASS 1,804 / DIFF 32 / BUILDFAIL 172 / REFUSED 7,149**. The
      frontier's hash-local item (`test_string_hash_alias_block_param_store`)
      was measured and PARKED: the boxed carrier alone does not build, carrier
      plus an unboxing `<<` arm answers `{dirs: "a"}` where CRuby answers
      `{dirs: "ax"}`, and only the third piece (a yielded String as a mutable
      `SpStr` handle) reaches CRuby's answer.
      Iteration 886 is a BASELINE RESTORE, not new work: the driver's full run
      `20261110-191314` reported `test_issue_3016` and `test_issue_3116`
      PASS→DIFF with unchanged emission, and the cause is ORACLE DRIFT — the
      reference `ruby` here is 4.0.9, which answers `Math.lgamma` sign `-1` at
      EVERY negative integer pole (including `-0.0`) and `+1` at `+0.0`, while
      the prelude helper still carried iteration 826's opposite measurement
      (`+1` at the poles). The interval rule already reproduces every
      non-integer row of the probed sign surface, so only the pole arm changed
      (`return -1 if f == x`); a `uses_lgamma` gate was built and reverted
      because the helper sits in the unconditional prelude (the manifest delta
      is the whole corpus either way). Both regressions are restored and the six
      corpus programs that mention `lgamma` match the baseline, so HEAD stays at
      **PASS 1,804 / DIFF 32 / BUILDFAIL 172 / REFUSED 7,149** and the next
      FULL run must re-baseline the manifest.
      Iteration 887 lands the nil-extension element model on an ALIASED local:
      `b = a.each_slice(2) { }` answers `a` itself in Ruby and the emitter
      already spelled it `a.tap { … }`, but then wrapped it in `sp_nilable(a)` —
      a COPY (`a.map { … }`) — so a gap store through `b` grew the copy and
      `test_nil_narrowing_flag_window` printed three booleans where CRuby prints
      six. `cr_scan_gap_arrays` now follows the alias (a self-returning iterator
      call with a block over a local whose only write is an array literal), so
      the ROOT takes the widened `Array(T?)` literal and the alias keeps the
      identity spelling (new `gap_aliases` set) while its store still goes
      through `sp_arr_gap_store`; `cr_gap_read_ok` gained the arms that make a
      widened local's reads admissible (a self-returning block iterator's
      receiver, an array query or nil predicate on the value, and a local
      element read's own consumption). One trap was measured and corrected: the
      ivar element-read arm RETURNS its recursion, so generalising it to locals
      intercepted `a[1] == nil` and turned the baselined PASS
      `test_user_eq_on_nil_slot` into a refusal — the local form only adds an
      acceptance. Manifest delta is exactly the target, and a 5-program
      gap-model subset reports five PASS, so the next adoption should read
      **PASS 1,805 / DIFF 31 / BUILDFAIL 172 / REFUSED 7,149** (one inventory
      row to remove at adoption).
      Iteration 888 closes the last un-parked BUILDFAIL family: Time's
      Rational-valued readers. `cr_time_lit_all`/`cr_expr_is_time_elem` accept
      an element read of a container literal whose every element is `TY_TIME`
      (so the Time field arms fire on `a001[0]`/`h003[:k]`), and a
      `uses_time_rational`-gated `SpRational` value plus
      `sp_time_to_r`/`sp_time_subsec` answer Ruby's `(n/d)`/`n/d` text (Integer
      0 for a whole second); both targets were hand-patched byte-identical to
      CRuby first — 2 BUILDFAIL→PASS over a 3-program manifest delta, 0
      regressions, so the next adoption should read **PASS 1,807 / DIFF 31 /
      BUILDFAIL 170 / REFUSED 7,149**.
      Iteration 889 gives the gated `sp_arr_head`/`sp_arr_tail` HASH and NIL
      arms (Ruby's `first(n)` answers a Hash's `[k, v]` pairs, while
      `Hash#last` and both nil receivers raise Ruby's NoMethodError — measured)
      — 1 BUILDFAIL→PASS (`test_poly_first_last_n`) over the 21 programs that
      emit the helper (18 PASS / 3 BUILDFAIL, no other transition), 0
      regressions, so the next adoption should read **PASS 1,808 / DIFF 31 /
      BUILDFAIL 169 / REFUSED 7,149**.
      Iteration 890 then gives a blockless `index`/`rindex`/`find_index` its
      Ruby Enumerator value: a `uses_index_enum`-gated `SpIndexEnum` wrapper
      (element order reversed for `rindex`, `each` answering the original index,
      `size` nil, Ruby's inspect label), recognised by
      `cr_blockless_enum_idx` through the analyzer's
      `(__enum_src_N = recv; …index)` wrap, with `nil` for `size`/`length` and
      `Enumerator` for `.class` — `test_array_index_blockless_enum`
      BUILDFAIL→PASS over a one-program manifest delta (0 regressions). The
      next adoption should read **PASS 1,809 / DIFF 31 / BUILDFAIL 168 /
      REFUSED 7,149**.
      Iteration 891 lands the nilable-Integer `case` and the nil-tolerant
      method-tail Array read: a case on an `Int64 | Nil` subject with RANGE
      labels was lowered to `Range#===` -> `value >= begin`, which does not
      compile (`undefined method '>=' for Nil`), while CRuby answers false for
      a nil subject (probed) — the case now lowers to an if/elsif chain over one
      temp (`(<range>).includes?(__v || 0_i64) && __v.is_a?(Int64)`, a `nil`
      label as `__v.nil?`), and a dynamic-index Array read that is its method's
      TAIL takes `[]?` when EVERY call site stores the answer into a nilable
      slot. `test_case_nilable_int_subject` BUILDFAIL→**PASS** byte-identically
      to CRuby over an exactly-one-program manifest delta, so the next adoption
      should read **PASS 1,810 / DIFF 31 / BUILDFAIL 167 / REFUSED 7,149**.
      Iteration 892 answers `NilClass#rationalize`/`#to_r` as `Rational(0, 1)`
      (`sp_rat_make(0, 1)`), fixing `test_nil_rationalize_variable`
      BUILDFAIL→PASS, and iteration 893 gives `String#to_str` a dispatch
      spelling for a receiver that may be a String (`sp_to_str_any`: a String arm
      answers the receiver, an unannotated generic arm calls the receiver's own
      `to_str`) and adds `s : String | SpStr` arms to `sp_mut_prepend`/
      `sp_mut_insert` — the mutable-string ivar slot is emitted as that union, so
      `sp_mut_prepend`'s generic raising arm was the overload Crystal picked and
      the program would have printed the wrong answer.
      `test_string_prepend_boxed_arg` BUILDFAIL→**PASS** byte-identically over an
      8-program manifest delta (7 PASS / 1 BUILDFAIL, 0 regressions), so the next
      adoption should read **PASS 1,812 / DIFF 31 / BUILDFAIL 164 / REFUSED
      7,150**.
      Iteration 894 claims `bytesize` beside the union `size`/`length` dispatch
      (a POLY/union receiver emits an inline `case`: String → `.bytesize`,
      SpStr → `.to_s.bytesize`, else Ruby's NoMethodError) and gives a POLY
      `<<`/`concat` operand Ruby's rule through the gated `sp_str_append_any`
      (String → itself, SpStr/Char → `to_s`, Int → its CODEPOINT via
      `sp_str_chr_of`, every other kind → Ruby's `TypeError: no implicit
      conversion of <class> into String`) — issue #4425's second half.
      `test_string_append_boxed_integer` BUILDFAIL→**PASS** byte-identically over
      a 4-program manifest delta (one held BUILDFAIL, two held PASSes, 0
      regressions), so the next adoption should read **PASS 1,813 / DIFF 31 /
      BUILDFAIL 163 / REFUSED 7,150**.
      Iteration 895 measured the queued `test_nilclass_bool_ops_conversions` as
      a FIVE-seam program (a nil-only local is pinned nilable, so
      `to_a`/`to_h`/`to_c`/`&` all assert or fail, on top of a `Complex` value
      the backend does not model) and parked it, then landed the survey's
      singleton `test_paren_arg_fresh_element_shared`: an argument like
      `show((n += 1; x.lines[0]))` is the nil-tolerant `[]?` (correct — Ruby
      answers nil for a miss) at a callee whose unannotated parameter Crystal
      monomorphizes `String | Nil`, so the body's `r.length` did not compile;
      `cr_body_uses_local_recv` (a parameter used as a method RECEIVER, minus
      the NilClass surface and safe navigation) plus `cr_arg_is_index_read`
      (a single-index `[]` read, looking through a parenthesised sequence) now
      assert at the call, the trade-off iteration 885 accepted for a maybe-nil
      argument. `test_paren_arg_fresh_element_shared` BUILDFAIL→**PASS**
      byte-identically over a 16-program manifest delta (9 baselined PASSes
      held, 5 BUILDFAILs held; `test_string_append_boxed_integer` also reads
      PASS because its baseline row predates iteration 894), 0 regressions, so
      the next adoption should read **PASS 1,814 / DIFF 31 / BUILDFAIL 162 /
      REFUSED 7,150**.
      Iteration 896 sizes every buffer that receives an emitted class name
      (`CR_CLASSNAME_CAP`, 1,024 bytes, at 49 sites) and refuses a name that
      does not fit BY NAME instead of truncating it, where a 700-byte class's
      declaration was cut at 511 and its `sp_box` helper's parameter at 255:
      `test_long_class_name_methods` BUILDFAIL→**PASS** byte-identically to
      CRuby (`7`, `21`, `8`), manifest delta exactly that one program, 0
      regressions, so the next adoption should read **PASS 1,815 / DIFF 31 /
      BUILDFAIL 161 / REFUSED 7,150**.
      Iteration 897 gives `IO#read(nil)` Ruby's rule (it reads the REST of the
      stream and answers `""` at EOF; probed on a file after a partial read and
      on a pipe): a literal nil, `n = nil` and the block parameter of
      `[nil, 3].each` all reach the gated `sp_io_read_may(io, n : Int?)`
      (`gets_to_end` for nil), decided by `cr_arg_may_emit_nil` —
      `test_file_read_nil_length` BUILDFAIL→**PASS** byte-identically, manifest
      delta exactly that program, 0 regressions over the 160
      `.read`/`readpartial` programs, so the next adoption should read **PASS
      1,816 / DIFF 31 / BUILDFAIL 160 / REFUSED 7,150**. Iteration 898 gives a
      block-local Ruby's nil reset at the top of the Crystal block — gated by
      `cr_reset_needed_walk` to a name read before its first write (or inside
      the value of a write to itself), because a blanket declaration collided
      with the typed declaration a pinned empty literal emits and regressed nine
      PASSes — `test_block_local_shadow` BUILDFAIL→**PASS**, so the next
      adoption should read **PASS 1,817 / DIFF 31 / BUILDFAIL 159 / REFUSED
      7,150**. Iteration 899 routes a definite-String receiver's two-argument
      `sub`/`gsub` with a MAYBE-NIL pattern or replacement through the gated
      `sp_str_sub_nil` (CRuby's probe order: the replacement's conversion first,
      "no implicit conversion of nil into String", then the pattern's, "wrong
      argument type nil (expected Regexp)"; only a static `TY_STRING` argument
      is claimed, so a Regexp pattern and a user-reopened `sub` keep their
      paths) — `test_issue_3198` BUILDFAIL→**PASS** over a one-program manifest
      delta, so the next adoption should read **PASS 1,818 / DIFF 31 /
      BUILDFAIL 158 / REFUSED 7,150**. The assigned
      `test_int_step_blockless_enumerator` was measured and parked: it needs an
      `SpIntEnum` value model, not a dispatch fix. Iteration 900 gives
      `Array#fill` Ruby's offset coercion: the `odd_fill` routing gate gains
      `TY_SYMBOL`/`TY_FLOAT`/`TY_STR_RANGE` starts (and
      String/Strbuf/Symbol/Float/Range lengths) so those shapes reach
      `sp_arr_fill`, and `sp_arr_fill_start` gains a TRUNCATING `when Float`
      arm with Ruby's `RangeError: float Inf|-Inf|NaN out of range of integer`
      (`class RangeError` is emitted when `uses_arr_fill` is set) —
      `test_array_fill_offset_check` BUILDFAIL→**PASS** over an 8-program
      manifest delta (the other 7 held), so the next adoption should read
      **PASS 1,819 / DIFF 31 / BUILDFAIL 158 / REFUSED 7,150**. The assigned
      `test_float_range_index_boxed` was measured and parked: its read half is
      expressible with a run-time `is_a?(Range)` dispatch plus a `to_int`
      normalizer, but its `c[x] = [9]` store (an `Int | Range` index) needs the
      emitted-union member / boxed-container model.
      Iteration 917 landed the statically frozen String receiver (an inline
      `<string>.freeze` or a single-write local raises Ruby's `FrozenError` on
      `concat`/`<<`): `test_string_concat_value_snapshot` BUILDFAIL→PASS with a
      one-program manifest delta. Iteration 918 then landed the rung 917 had
      sized in three pieces: the mutable-String BLOCK parameter
      (`cr_value_is_spstr_array_lit`/`cr_read_is_spstr_elem_param` answer
      `cr_scan_is_spstr` for a block's first parameter over an Array of
      mutable Strings, so the callee's parameter is `String | SpStr`), the
      MUTATING receiver is no longer nil-tolerant (both `sp_mut_slice` arms
      clear `nil_ok`, a latent bug for every `p x[i][start, len]`), and Ruby's
      frozen bit reaches a container ELEMENT (`x.freeze` on a definite String
      emits `SpFrz.freeze(<expr>)`, the registry keys a Reference by
      `object_id`, and a program with a freeze call emits the gated
      `sp_str_shovel_frz` overloads that check it) —
      `test_iter_elem_handed_to_appender` BUILDFAIL→PASS byte-identically to
      CRuby, manifest delta exactly 14 freeze-shaped programs, 0 regressions
      over a 361-program `.freeze`/slice subset and a 4-program run of the
      changed programs outside it, so HEAD reads **PASS 1,848 / DIFF 33 /
      BUILDFAIL 140 / REFUSED 7,136**. Iteration 919 landed the comparator
      block's nil answer: a gated `sp_cmp_fail(x, y) : NoReturn` with the
      `sp_cmp_user` render, `sp_min_cmp`/`sp_max_cmp` taking
      `&block : (T, T) -> Int32 | Int64 | Nil`, the new gated
      `sp_sort_cmp`/`sp_sort_bang_cmp` (Crystal's own sort raises ITS text,
      `Comparison of 2 and 1 failed`, where Ruby says `comparison of A with b
      failed`), and an emitter arm claiming `sort`/`sort!` with a comparator
      block on an array receiver (a block with a `break` keeps the old path) —
      `test_sort_block_nil_answer` BUILDFAIL→PASS byte-identically to CRuby,
      manifest delta exactly the 7 emitted comparator programs (4 PASS and 3
      BUILDFAILs held), 0 new DIFF, so HEAD reads **PASS 1,849 / DIFF 33 /
      BUILDFAIL 139 / REFUSED 7,136**. Iteration 920 gives `count` on a
      blockless pair Enumerator its Ruby answer — a gated `class Enumerator(T)`
      reopen with `count(x)` and `count(&block : T ->)`, the `__enum_*`
      passthrough's `.size` for the no-argument form, and the auto-splat row
      that destructures the pair Array for a 2+ parameter block —
      `test_gc_ivar_set_receiver_root` BUILDFAIL→PASS byte-identically to
      CRuby, manifest delta exactly that program, 0 PASS regressions over the 40
      `each_with_index` and 30 `.count` programs, so HEAD reads **PASS 1,850 /
      DIFF 33 / BUILDFAIL 138 / REFUSED 7,136**.
      Iteration 921 lands the loose comparator answer: Ruby's `rb_cmpint`
      surface (nil/NaN → `sp_cmp_fail`, an Integer is the comparison, a Float its
      sign, a String/Symbol raises Ruby's `comparison of <Class> with 0 failed`)
      through the new gated `sp_cmp_int`, with the four comparator helpers
      taking `&block : (T, T) -> U`; a mixed-literal read selecting a `<=>`
      result is cast to Crystal's Int32. `test/sort_block_nil_compare`
      BUILDFAIL→PASS over a 7-program manifest delta (all re-run; four PASSes
      held, `test_comparator_block_arity` BUILDFAIL→DIFF on an algorithm-defined
      qsort order, inventory row owed at the next adoption), so HEAD reads
      **PASS 1,851 / DIFF 34 / BUILDFAIL 136 / REFUSED 7,136**.
      Iteration 922 lands ordered comparisons on a poly/union value: the gated
      `sp_rel_any` dispatches on the receiver's kind (numeric across kinds,
      String/Symbol/Time, one arm per program class that defines an ordered
      operator, Ruby's `NoMethodError`/`ArgumentError` texts) for a
      mixed-literal element read or a union parameter, and
      `cr_select_narrow_class` narrows a `select { |v| v.is_a?(C) }` over a
      mixed literal with a checked element cast. That is 2 BUILDFAIL→PASS
      (`test/poly_user_relop_no_coerce`, `test/time_cmp_nilable_operand`) over
      a 7-program manifest delta, all re-run (five PASSes held, no new DIFF),
      so HEAD reads **PASS 1,853 / DIFF 34 / BUILDFAIL 134 / REFUSED 7,136**.
      Iteration 4 of the 2026-11-17 run adopts the naming survey (n2): the
      `const_get(:LITERAL)` fold on a NAMED program module (receiver resolved to
      a program class/module or Object, constant found through the emitted
      superclass chain and Object, a miss raising Ruby's NameError text, a
      computed name and an included-module miss left refused) is one
      REFUSED→PASS (`test/const_get_literal`) over an exactly one-program
      manifest delta, 0 regressions, so HEAD reads **PASS 2,026 / DIFF 32 /
      BUILDFAIL 109 / REFUSED 6,990**; the rest of the naming space is measured
      as parked (class-value / Struct factory, exception catch mapping, the
      analyzer's `__spinel_cg_*` lowering). Iteration 8 of the 2026-11-17 run
      lands the first slice of the emitted-union member dispatch: `sub`/`gsub`
      with a HASH replacement on a union/poly receiver emits a run-time `case`
      (String -> `sp_gsub_hash`, SpStr -> the same on `.to_s`, else Ruby's
      `NoMethodError`), `test/poly_gsub_str_str_hash` BUILDFAIL→PASS with a
      one-program manifest delta, so HEAD reads **PASS 2,032 / DIFF 32 /
      BUILDFAIL 109 / REFUSED 6,984**; the item's `map`/`each` slice is
      measured CORPUS-DEAD (`experiments/2026-11-17-union-member-dispatch.md`).
      Iteration 22 of the 2026-11-17 run (the `instance_exec` family's second
      slice) gives the arm Ruby's LENIENT block arity at the call site (the
      lambda takes exactly the block's required parameters; a surplus argument
      is evaluated and dropped, a missing one is `nil`), yields the RECEIVER to
      an `instance_eval` block, reads the receiver's ivars through the class's
      generated `sp_ivar_get` (unboxed, `cr_ie_ivars_ok` resolving every read in
      the class chain; `cr_scan_ie_ivars` sets `uses_ivar_get` because class
      bodies precede the statements) and dispatches a BARE call in the block on
      the receiver when its class chain defines it (`cr_class_defines_method`) —
      plus the per-class `sp_ivar_get` de-duplicating an inherited slot and the
      quoted `:"@v"` symbol spelling. Three REFUSED→PASS
      (`instance_exec_capture`, `instance_exec_lenient_arity`,
      `instance_exec_valuetype`) over a six-program manifest delta, 0 other
      status moves on the 146-program family subset (old binary 6/140, new
      9/137), so HEAD reads **PASS 2,064 / DIFF 32 / BUILDFAIL 110 / REFUSED
      6,951**. Iteration 27 of the 2026-11-17 run lands the builtin-receiver
      rung: `cr_recv_ty` reports the call's receiver kind for the `self` the
      analyzer injects for a receiverless call inside a rebinding block, and
      the `length` rename refuses only for a CLASS instance method of the name
      (a top-level `def` is Object's private method and never shadows a
      receiver's own). One REFUSED→**PASS**
      (`instance_exec_builtin_receiver_method_names`, byte-identical) over an
      exactly one-program manifest delta; the 146-program family subset moves
      23/123 to 24/122 with the three canaries still refused, so HEAD reads
      **PASS 2,079 / DIFF 32 / BUILDFAIL 110 / REFUSED 6,936**.
      Iteration 30 of the 2026-11-17 run extends the proc arm to the
      `->(..) { }` / `lambda { }` literal: **12 REFUSED→PASS** over an emission
      delta of exactly 20 programs, with 6 REFUSED→BUILDFAIL and 2
      REFUSED→DIFF exposures at each program's next unrelated seam (two
      inventory rows owed at the next adoption), so HEAD reads **PASS 2,095 /
      DIFF 34 / BUILDFAIL 116 / REFUSED 6,912**. The iteration-28 sweep's 26
      sole-obstacle `->` programs give 0 PASS — each claimable one hides a
      second, unrelated defect — and the gains come from the wider lambda
      surface (measured in `experiments/2026-11-18-lambda-literal-slice2.md`).
      Phases n141–n148 (the 2026-11-27 → 2026-11-30 runs) then close the
      Rational surface (`to_r`/`rationalize`), the block forward and the
      regexp dialect/backref work, Ruby's `retry` (a synthetic begin loop),
      and (n148) a method-tail `Hash.new(default)` whose callers read the
      default: HEAD reads **PASS 2,353 / DIFF 34 / BUILDFAIL 94 / REFUSED
      6,676** (9,159 programs, 2,483 emitted), the baseline still measured at
      run `20261130-193614` plus four emitter commits awaiting the driver's
      next run. Phases n149–n175 then carry HEAD to **2,422 PASS / DIFF 34 /
      BUILDFAIL 104 / REFUSED 6,597**, and phase n176 (2026-12-01) gives
      `Integer#pow` and `**` Ruby's answer for a LITERAL NEGATIVE exponent
      (an Integer for a base of 1 or -1, the Rational `1/base**|e|` otherwise
      and `ZeroDivisionError: divided by 0` for a zero base, against Crystal's
      run-time `ArgumentError`): **3 REFUSED→PASS** over a three-program
      manifest delta, 0 regressions, so HEAD reads **PASS 2,425 / DIFF 34 /
      BUILDFAIL 104 / REFUSED 6,594**. Run `20261201-132011` was then adopted
      at 2,430 PASS (phase n178), n179 added a `super` into a program module
      (+3) and phase n180 (2026-12-01) translates `raise ..., cause: <c>`
      through a gated `sp_raise_cause` applying Ruby's rule that an explicit
      cause replaces every implicit one, that `cause: nil` suppresses it, and
      its `TypeError`/`ArgumentError: circular causes` checks — **5
      REFUSED→PASS** over a twelve-program manifest delta, 0 regressions, so
      HEAD reads **PASS 2,438 / DIFF 34 / BUILDFAIL 106 / REFUSED 6,577**
      (2,582 emitted). Later phases carry HEAD to **2,485 PASS / DIFF 34 /
      BUILDFAIL 114 / REFUSED 6,524** (see `docs/internals/crystal-backend.md`
      and STATE.md for each). Phase n199 (2026-12-02) emits the analyzer's
      builtin-Method wrapper (`def __bam_N(__bam_r, ...) = __bam_r.<sym>(...)`)
      at its call site as the builtin call it forwards, carrying Ruby's arity
      rule for a binop wrapper and declining the rest-parameter (runtime
      arity dispatch), boxed-receiver and accessor shapes —
      `builtin_array_method_capture` REFUSED→**PASS**, a one-program manifest
      delta, 0 regressions. Phases n200–n208 then worked the proc/Method value
      family: the `__enum_*` passthrough (+9 PASS), `filter_map`, Ruby's
      LENIENT `proc` arity at the `.call` site, static Proc introspection
      (`arity`/`lambda?`/`parameters`, a literal introspection-only proc emits
      `nil`), `Symbol#to_proc` as a value (+2 PASS) and (n208) `Proc#to_proc`
      on a proc value as the value itself — `test/proc_to_proc_self`
      REFUSED→**PASS**, a one-program manifest delta, 0 regressions. HEAD reads
      **PASS 2,504 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,503**
      (2,656 emitted of 9,159).
      Phase n209 then made `Proc#===` call the proc (explicit site and case
      label) and phase n210 pinned a `when` label that IS a proc literal and
      typed a label-only proc's parameter from the case subject
      (`test_case_when_proc_param_type` REFUSED→**PASS**, a one-program manifest
      delta, 0 regressions), so HEAD reads **PASS 2,506 / DIFF 34 / EXITDIFF 2 /
      BUILDFAIL 116 / REFUSED 6,501** (2,659 emitted of 9,159).

- [ ] **M4 — frozen acceptance set at 100%.**
      At M4 start, freeze the set into `.agent-loop/acceptance.txt`:
      every `test/crystal_*.rb` file, plus every key marked `PASS` in the
      then-current `test/crystal_corpus_baseline.txt`. Done when a full corpus
      run reports PASS for every key in that file and every frozen test file
      passes under `scripts/crystal_difference_test.sh` (or an equivalent
      explicit run). This is the milestone where "all tests pass" is literally
      true, by definition.

- [ ] **DONE —** all boxes above checked at HEAD, the gate green, the tree clean.
      Write `.agent-loop/DONE` so the driver exits 0.

## Bookkeeping contract

A green build is not a finished iteration. In the same commit:

1. regenerate `test/crystal_emission_manifest.txt` after any intentional
   emission change, and review that its diff names only the programs meant to
   change;
2. add/refresh the `test/crystal_diff_inventory.tsv` row for every new DIFF;
3. re-baseline `test/crystal_corpus_baseline.txt` from a corpus run that is
   COMPLETE and whose `env.txt` fingerprint matches the current toolchain — a
   delta run qualifies, because the fingerprint is part of its cache key and
   every program whose emitted `.cr` or test source changed was rebuilt. A
   `kind=full` run is mandatory at least every 7 days as the cache backstop;
4. append the phase entry to `docs/internals/crystal-backend.md`
   (phase, change, PASS count, regressions);
5. update `.agent-loop/STATE.md`, tick the milestone here, and keep its
   machine-readable `claim:` line current (`crystal_status.sh` reads it;
   `--check` fails when it is missing, when the newest run is older than 24h,
   or when more than 10 emitter commits have landed since it).

## Stopping

The loop stops on: DONE plus a green gate, `.agent-loop/STOP`, the iteration
cap, three corpus cycles with no progress, or two consecutive corpus
regressions. Blocked items are parked in `BLOCKERS.md`, not silently dropped.
