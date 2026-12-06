# 2026-12-05 — Ruby's blockless map/select Enumerator VALUE on an untyped receiver

Item: `## NEXT` — `test/poly_blockless_map_enum.rb` (BUILDFAIL at HEAD `d52308525`).

## Hypothesis

The build error is `'Array(Int64)#map' is expected to be invoked with a block`
at `e = h[:k].map()`: the analyzer leaves `h[:k]` and the ternary-bound `a`
untyped (`TY_UNKNOWN`/`TY_POLY`), so every existing blockless-`map`/`select` arm
(gated `ty_is_array(srt) || ty_is_obj_array(srt) || srt == TY_POLY_ARRAY`) misses
them and the emitter emits a plain `<recv>.map()`. A carrier that models Ruby's
blockless-Enumerator VALUE (source + pending op) should make the program build
and answer CRuby's output.

## Discriminating probes (before writing any emitter code)

1. `v1.rb` `h = {k: [3,1]}; p h[:k].map` and `v3.rb`
   `a = x > 0 ? [3,1] : "s"; p a.map` — `SPINEL_CRYSTAL_WHYS=1` shows **no
   refusal**: the emission is a plain `.map()`, so the shape is unclaimed, not
   refused. `v2.rb` (a local bound to an array literal) hits the *named refusal*
   for a concrete array — that refusal must stay.
2. Crystal answers **nil** for `Array#each` with a block
   (`/tmp/opencode/n288/e1.cr`, `e2.cr`: `x = (a.each() do |q| q end); p x` →
   `nil`, and the same for `a.each { |q| q }`). So the value position of a
   self-returning iterator needs the existing `tap` wrap, and the wrap's gate is
   part of this rung (it did not fire for the untyped `h[:k]`).
3. The hand-patched `.cr` (`.agent-loop/experiments/2026-12-05-blockless-map-enum-value-handproof.md`,
   `/tmp/opencode/n287/t7.cr`) reproduced CRuby's 16-line answer byte-identically,
   so the runtime shape was already proven; this turn only had to reach it.

## Landed change (`src/codegen_crystal.c`)

* `uses_enum_value` flag + a gated prelude: `sp_enum_ruby_name`,
  `sp_enum_elems` (Array → itself, Hash → pair Arrays, Range → `to_a`, else
  Ruby's `NoMethodError`), `sp_enum_each_op(src, op)` (per-kind pending-op
  dispatch; `each` answers the source as Ruby's self-returning iterator does) and
  `struct SpEnumV(S)` with `to_a`/`entries`/`each(&)`/`each`.
* Shape classifier `cr_enum_value_shape` → `cr_enum_source_kind`:
  `CR_ENUM_SRC_SOME` (one concrete container: an Array/Hash/Range literal, a `[]`
  read out of a literal container whose stored values are all containers, or a
  single-write local bound to one) and `CR_ENUM_SRC_OTHER` (a union of shapes,
  e.g. a ternary with an Array and a String branch).
* `cr_enum_pending_op` — blockless `map`/`collect`/`select`/`reject`/`filter`
  (canonically `map`/`select`/`reject`) on a `TY_UNKNOWN`/`TY_POLY` receiver,
  gated off a concrete container kind, `cr_recv_boxed`, `ty_is_obj_array` and a
  program method of the name → `SpEnumV.new(<recv>, "<op>")`.
* The block form of the same family **plus `each`** on `CR_ENUM_SRC_OTHER` →
  `sp_enum_each_op(<recv>, "<op>") do … end`.
* `.class` on such a value (call form or a local bound to it) folds to
  `SpClassName.new("Enumerator")` next to the existing blockless-select/index arms.
* `cr_emit_self_return_wrap` accepts an `enum_cont` receiver
  (`CR_ENUM_SRC_SOME` and not boxed) — the fix for probe 2.

## Measurement

* Target: emits, builds with `--release`, stdout **byte-identical to CRuby 4.0.9**
  (16 lines) and to `test/poly_blockless_map_enum.rb.expected`.
* Emission manifest delta: **exactly one row**, `test_poly_blockless_map_enum`
  (`2dbfd9fa…` → `3cf148ee…`). No other program's emitted `.cr` changed, so no
  other corpus verdict can move.
* Targeted subset: the 60 baselined-PASS enum/each/select/map/count programs plus
  the target, through `scripts/crystal_corpus.sh` — see STATE/phase entry.

## Residual (recorded, not shipped)

* A union source whose *untaken* branch is not a container (`a = x > 0 ? [3,1] :
  "s"`) answers `Enumerator` for `a.map.class` where CRuby would raise
  `NoMethodError` on the String branch; `to_a`/`each` do raise Ruby's
  `NoMethodError` there. This is the standing union-model trade-off the `sp_*_any`
  family already accepts (the taken arm answers, an unmodelled arm raises).
* The concrete-array blockless-`map` refusal stays: Ruby's answer there is a
  LAZY Enumerator and the backend's Enumerator is eager.

## Validation (the same turn)

* `make -j bin/spinel` clean; the target emits, `crystal build --release` builds, and
  its stdout is byte-identical to live CRuby 4.0.9 and to
  `test/poly_blockless_map_enum.rb.expected` (16 lines).
* Emission manifest: exactly ONE row changed
  (`test_poly_blockless_map_enum` `2dbfd9fa…` → `3cf148ee…`), 2,853 emitted
  unchanged — so no other program's verdict can move.
* 78-program regression subset through the corpus harness (the enum/`each`/`map`/
  `select`/`count` PASSers, the self-return-wrap and blockless-Enumerator
  neighbours): 74 PASS / 3 REFUSED / 1 BUILDFAIL, and diffed against
  `test/crystal_corpus_baseline.txt` the ONLY transition is
  `test_poly_blockless_map_enum` BUILDFAIL→PASS. The three lazy-Enumerator
  neighbours (`test_blockless_enum_to_a_ignores_block`,
  `test_enum_with_index_map`, `test_enumerator_each_blockless_self`) are REFUSED
  in the baseline and still are; `test_int_step_blockless_enumerator` is BUILDFAIL
  in the baseline and still is. 0 PASS regressions.
  (Harness note: the corpus list/baseline keys are `test_<name>` while the files are
  `test/<name minus test_>.rb` — convert with `sed 's|^test_|test/|; s|$|.rb$|'`, or
  the subset silently runs nothing.)
* `bash scripts/crystal_agent_gate.sh`: **green** (build, refusal honesty, emission
  manifest, DIFF inventory at 38 rows, difference ledger agree=178 refuse=18
  diverge=0 — identical to the pre-change baseline gate).
* `bash scripts/crystal_status.sh --check`: PASS, claim line advanced to
  `pass=2695 diff=38 exitdiff=2 buildfail=118 refused=6306 measured=20261205-124328`.
