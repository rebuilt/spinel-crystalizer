# 2026-11-20 — the method-value literal the analyzer already widened (phase n18)

Item: `test/value_leaves_rescue_modifier` (BUILDFAIL at HEAD, 2,165 PASS).
The n17 arm emits `use(q)` as `sp_shovel_any(q, "s")`; the call-site
instantiation is `q : Array(Int64)` (the four methods `guarded`,
`recovered`, `in_an_arm`, `in_a_return` each answer a plain integer array
through a rescue modifier / if / return), so the `forall T` overload
type-checks `a << v` with `T = Int64`, `v : String` and fails.

## Hypotheses

H1: boxing the four methods' tail literals (every literal in their value
positions) into the boxed carrier is sufficient — the whole chain then reads
`Array(SpValue)` and `sp_shovel_any(a : Array(SpValue), v)` boxes `"s"`.

H2: the emitter can read the fact from the ANALYZER instead of re-walking the
value positions: the upstream fix `181e415f1` ("Look through the rescue
modifier in value_leaves_ex") made `array_src_walk` reach these leaves, and
that walk (a) sets `Scope.ret_poly_array_pin` on the answering method and
(b) stamps the literal node `c->arr_want[lit] = TY_POLY_ARRAY`.

## Probes

1. Hand-patch (`/tmp/opencode/exp/n11/b4.cr`): box the 10 tail literals of
   the four methods (`[sp_box(1_i64), sp_box(2_i64)] of SpValue`, elements
   through `sp_box`), nothing else. `crystal build --release` OK, run is
   **byte-identical to CRuby**. H1 holds.

2. Temporary debug prints in `codegen_program_crystal` (after
   `cr_scan_array_store_boxing`) and in the `NK_ArrayNode` emit arm:
   - `ret_poly_array_pin` fires on exactly the four scopes
     (`guarded`, `recovered`, `in_an_arm`, `in_a_return`);
   - eleven non-empty literals read `comp_ntype == TY_POLY_ARRAY`: the 10
     tail literals **with `arr_want[lit] == TY_POLY_ARRAY` and a pinned
     scope**, plus the top-level `[guarded, recovered, ...].each` literal
     with `arr_want == TY_UNKNOWN` (TY_POLY_ARRAY by inference, NOT stamped)
     — boxing THAT one would bind the block parameter to an SpValue and
     `use(a)` would have no `sp_shovel_any` overload for it.

   Conclusion: `arr_want[lit] == TY_POLY_ARRAY && scope->ret_poly_array_pin`
   is exactly the discriminator; `comp_ntype` alone over-boxes.

## Decision

New emitter arm in `NK_ArrayNode`: a non-empty literal whose own
`arr_want` stamp is `TY_POLY_ARRAY` and whose enclosing scope carries
`ret_poly_array_pin` emits the boxed carrier (the same `([...sp_box...] of
SpValue)` spelling as the `arr_box_lits` arm). No analyzer change: the fact
is already computed and stamped by the shared pass; the emitter reads it
("one place per decision").

Measured after implementing: manifest delta + targeted corpus runs.
