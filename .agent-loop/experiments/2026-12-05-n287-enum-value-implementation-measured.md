# 2026-12-05 — n287 blockless map/collect/select/reject/filter Enumerator VALUE: implementation measured (reverted for a concurrent writer)

## Hypothesis

`test/poly_blockless_map_enum.rb` fails at HEAD with

    can't use `Pointer(Int32)` as ::Pointer(Int32)'s type argument: type arg must be Pointer, Reference, Struct, Enum or Nil

because an untyped (`TY_UNKNOWN`) receiver makes the analyzer's
blockless-`map` rewrite emit the boxed template call
`__enum_map__0((nil | Array(Int64 | String)))`, whose untyped element
parameter becomes `SpinelBox::Boxed(Pointer(Int32))`.  The rewrite only
fires when the call's value is *used* (`.class`, `next`/`peek`/`rewind`),
so the fix is a real Ruby Enumerator VALUE for the receivers the emitter
can prove, before that rewrite.  The value must NOT be the materialized
runtime `Enumerator(T)` n286 measured (it cannot hold a union receiver
whose arms are not Enumerable — see
`2026-12-05-blockless-map-enumerator-value.md`).

## Hand-proof (already recorded)

`/tmp/opencode/n287/patch.py` → `patched.cr` → `crystal build --release`:
byte-identical to CRuby 4.0.9 (`ref.out`).  A CRuby probe
(`/tmp/opencode/n287/to_a_probe.rb`) shows a blockless `select`/`reject`/
`map`/`collect`/`filter`/`to_enum` `.to_a` answers the WHOLE source, so the
`to_a` of the value is source-materialization for every one of those five
ops — `each`/`map!`/`find_all` would be the only ops whose element answer
differs, and they are not claimed here.

## Runtime shape (gate-green as emitted)

A gated `struct SpEnumVal(S)` carrying `@src` + `@op`, with

    sp_enum_val(src, op)   # Array → the value; Range → the value over to_a;
                           # else Ruby's NoMethodError naming the op
    sp_enum_src(src, op)   # Array → itself; Range → to_a; else the same raise

plus `next` (Ruby's `StopIteration` with `sp_enum_value_result` as
`#result`, `sp_enum_raise_no_method` for an op the source cannot do),
`peek` (buffered, re-created on `rewind`), `size` (Array literal →
`arr.size`, Range → `(last-first).abs+1` when both ends are literal
Numeric, else nil), `to_a` (`s.is_a?(Array) ? s.dup : s.is_a?(Range) ?
s.to_a : [] of Int64`), `each` (Array → each, Range → `to_a.each`; Crystal's
`Iterator#each` self-returns, which is Ruby's answer), `first`/`first(n)`,
`inspect` (`#<Enumerator: <src inspect>:<op>>`) and `class` →
`SpClassName.new("Enumerator")`.  Emitted once per program under
`g->uses_enum_value`; the flag must also join the NoMethodError-helper
gate, because `sp_enum_raise_no_method` renders Ruby's message.

## Proof helper (the piece that made the delta exactly one program)

`cr_enum_source_kind(g, node, depth)` returns `CR_ENUM_SRC_SOME`
(Array / finite-Range source), `CR_ENUM_SRC_OTHER` (String/Symbol/number/nil
literal, or an `if` whose else arm is missing) and 0 = unknown.  It peels
parentheses, follows a single-write local (including the analyzer's
`__enum_src_N`), follows `[]` on a hash literal — directly, or through a
single-write local (`h[:k]` reaches the literal only that way) — when every
value is provable, and unions the branches of an `if`/`unless`.
0 keeps HEAD's spelling, so nothing else in the corpus is touched.

Three consumers:

* **A. the value arm** — a blockless `map`/`collect`/`select`/`reject`/
  `filter` on a receiver whose TyKind is NOT array / obj_array / hash /
  poly_array / range (that exclusion keeps the concrete blockless-`map`
  named refusal and `cr_blockless_enum_sel` untouched) and whose source the
  proof answers SOME: emit `sp_enum_val(<recv>, "<op>")`.
* **B. the MIXED-union receiver WITH block** for those same five names
  (not `each`) — materialize through `sp_enum_src` so the block runs over
  the source.  It must be checked BEFORE the self-return wrap, because
  `cr_emit_call_special` runs before `cr_emit_self_return_wrap`: claiming
  `each` here would steal the `tap` case, which is why `each` is not
  claimed.
* **C. `cr_emit_self_return_wrap`** — additionally accepts a source the
  proof answers, and emits its receiver through a new
  `cr_emit_iter_recv` that spells `sp_enum_src` only for a MIXED receiver;
  the arm is refused for a block that can `break`.
* **D. `.class`** folds to `SpClassName.new("Enumerator")` through
  `cr_call_is_enum_value` / `cr_local_binds_enum_value` added to the fold
  list.

## Measured result at HEAD `f6c8a5f78`

With that implementation the compiler built clean and
`bin/spinel --target crystal test/poly_blockless_map_enum.rb -S` built with
`crystal build --release` and printed output **byte-identical to CRuby
4.0.9**.  Gate legs: build PASS, refusal gate PASS, DIFF inventory PASS
(38 rows), difference ledger PASS (agree=178, refuse=18, diverge=0); the
only red leg was the emission manifest, and `crystal_emission_manifest.sh
generate` showed a delta of **exactly one row**
(`test_poly_blockless_map_enum` `2dbfd9fa…` → `e858ce8a…`) — no other
program's emission changes, which is the confirmation the gate's
unconditional-prelude trap (n286: 2,657 emitted programs) was avoided.

Two emission bugs were found and fixed by that run and must not be
re-introduced:
1. a missing closing quote in the emitted `sp_enum_val(…, "map")` op
   spelling (no compile warning: it was swallowed into the next token);
2. the `h[:k]` source is reachable only through the local→hash-literal
   peel, so without it the arm does not fire and the program keeps the old
   (BUILDFAIL) spelling.

## Why nothing was committed

A second writer (the loop driver's own next iteration, session 3407855)
was running the same item at the same time: the working-tree
`src/codegen_crystal.c` was reverted under this turn at 20:38 (its rebuilt
`bin/spinel` no longer contains `sp_enum_val`), and `.agent-loop/STATE.md`,
`.agent-loop/BLOCKERS.md` and
`2026-12-05-blockless-map-enum-value-handproof.md` are that writer's
uncommitted changes.  Per the one-writer rule this turn therefore left the
tree alone; the corpus subset run under `/tmp/opencode/n287` (and
`/tmp/opencode/n287b`) used the old binary and its verdicts are not
trustworthy.

## Next step (for whoever lands n287)

Re-apply the shape above on a clean tree, re-run the gate plus a targeted
subset over `poly_blockless_map_enum`, `blockless_enum_to_a_ignores_block`,
`enum_with_index_map`, `enumerator_each_blockless_self` (the last three must
stay REFUSED), expect the one-row manifest delta, then do the bookkeeping:
HEAD target after the +1 PASS step is **2,693 PASS / DIFF 38 / BUILDFAIL
120 / REFUSED 6,306**, measured run still `20261205-124328`.
