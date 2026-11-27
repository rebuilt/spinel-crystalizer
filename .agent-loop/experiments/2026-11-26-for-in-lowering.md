# 2026-11-26 — lowering `for ... in` in the Crystal emitter (n134)

## Hypothesis

`NK_ForNode` is refused unconditionally (no arm in `cr_emit_stmt`), so every
program whose only obstacle is a `for` loop is a REFUSED the emitter could
remove: `for x in COLL; body; end` is `COLL.each { |x| body }` **except** that
the loop variables belong to the enclosing scope. The handoff named nine
sole-obstacle programs; the emitter's own manifest measures the real blast
radius, so the first job was to find out how many programs the lowering can
actually move.

## Obstacle census (measured, not taken from the handoff)

| list | how built | size |
|---|---|---|
| sources mentioning `for ` | `grep -l '\bfor\b'` over `test/*.rb` | 196 |
| sole first obstacle is the `for` refusal | per-program `SPINEL_CRYSTAL_WHYS=1` | 11 |
| first obstacle is the `for` refusal | same sweep | 15 |

The authoritative number came after the change: **exactly 8 of 9,159 programs
change emission** (`scripts/crystal_emission_manifest.sh generate`, 2,426 →
2,434 emitted, 6,733 → 6,725 refused, and no *existing* row changed hash). The
handoff's nine-program list is not that set — eight of its names refuse earlier
for unrelated reasons (e.g. `for_over_boxed_collection`'s receiver is a boxed
value, `format_arg_rooting`'s first obstacle is `forward_args`).

## CRuby semantics probe

```
r = (1..2); for u in r; end; p u        #=> 2      (last element, still in scope)
for u in []; end; p u                   #=> nil    (never assigned == nil)
for u in [1]; u = 9; end; p u           #=> 9      (the body's own write)
v = (for u in [1]; end)                 #=> [1]    (for's VALUE is the collection)
for a, b in 1..3                        #=> [1, nil] [2, nil] [3, nil]
for a, b in [[1, 2]]                    #=> [1, 2]
for a, b, c in [[1, 2]]                 #=> [1, 2, nil]
for x, in [[1, 2], [3, 4]]              #=> 1, 3   (a one-name MultiTarget)
for kv in {"k" => 1}                     #=> ["k", 1]
```

So: value position stays refused (`for` answers its collection, which the
statement lowering cannot answer); a one-name `MultiTargetNode` must still
destructure; and a scalar element binds nil to every name after the first.

## Crystal typing probe

`p1.cr` (no read after the block) compiles a variable first assigned inside the
block; `p2.cr` (read after) fails with *"this 'x' is used before they are
initialized"*. So an enclosing-scope **pre-declaration** is needed only when the
program reads the name outside the loop — and Crystal's rule means an earlier
`for` does **not** supply it: its assignment is inside a block, which Crystal
binds as a block-local. Same for a write inside any block.

## The lowering

`cr_emit_for` (statement position only, `src/codegen_crystal.c`, before the
while/until section):

* collection gate `cr_for_collection_ok`: `ty_is_array`, `TY_POLY_ARRAY`,
  `ty_is_hash`, `TY_RANGE`, `TY_STR_RANGE`. Anything else (a boxed value, ENV, a
  String, a user object with its own `each`) keeps a named refusal
  (`a `for ... in` loop over a polymorphic, unknown or non-iterable collection`).
* target gate `cr_for_index_names`: one or more plain locals (max 8); a computed
  target, an ivar or a splat target is a named refusal.
* emits `COLL.each() do |__spf<id>|` + the binding + the body + `end`. The loop
  variable is assigned, never a block parameter, because it is the enclosing
  Ruby local.
* binding by `cr_for_target_form`: Hash → each name takes its index (Crystal
  yields a Tuple, `sp_masgn_at` opens it); Range → the element is a scalar, so
  the first name takes it and the rest get `nil`; an array literal whose
  elements are all arrays of arity ≥ the name count → `sp_masgn_at` with the
  existing `cr_target_all_nil_safe` assertion; an array the emitter cannot size →
  `sp_masgn_at` **without** assertions (Ruby's value there is nil — asserting is
  a wrong answer, a nilable local that will not type is only a build error);
  a mixed or splatted element list → named refusal.
* one-name over a Hash takes Ruby's `x = [key, value]`.
* pre-declaration: only when the name is read after the loop outside the body
  (`cr_for_read_after`, a parent-chain climb, not a node-id comparison), nothing
  wrote it earlier in the program (`cr_for_bound_before`), and the emitter has
  not already declared it (`nameset_has(&g->locals, ...)`, which also covers an
  enclosing method or block parameter). Its value is the collection's first
  literal element when that is provable (`cr_for_first_literal`: array-literal
  head, Hash pair, Range begin — a non-empty literal always runs the body, so
  the value is never observable and the type stays exact) and `nil` otherwise.

## Measured

* Probes `f1/f2` (read-after / no-read-after) and the two 14-shape programs
  `g.rb`, `i.rb` (Hash one-name + two-name, Range multi-target, array of arrays,
  three names over two members, nested loops, `next`/`break`, string elements,
  post-loop reads, `for` inside a `def`, accumulator sum) build and are
  **byte-identical to CRuby**, `unsupported=0`.
* Corpus over exactly the 8 manifest-delta programs
  (`bash scripts/crystal_corpus.sh /tmp/for_delta.txt /tmp/forfinal2 8`):
  **6 PASS** (`test_attr`, `test_for_index_other_writes`,
  `test_for_multi_index_over_range`, `test_for_over_paren_collection`,
  `test_for_var_two_element_types`, `test_scan_subject_for_target`),
  **2 BUILDFAIL**, **0 DIFF**. No other program's emitted bytes changed, so no
  baselined verdict can move.
* The two BUILDFAILs are honest REFUSED→BUILDFAIL exposures at their next,
  unrelated seam: `test_bundle_misc_c_35` — `expected argument #1 to
  'Array(Int64)#*' to be Int, not String`; `test_loop_value_break_classes` —
  `undefined method 'map' for Nil (compile-time type is (Found | Nil))`, the
  parked nilable-receiver model.

## Refusals the rung leaves in place (measured, not guessed)

* `for x in []` — an empty array literal is `TY_UNKNOWN`/`TY_POLY` to the
  analyzer, so the element type is unknowable. No corpus program asks for it.
* `for x in coll` inside a `def` whose parameter the analyzer leaves polymorphic
  (the named `...polymorphic, unknown or non-iterable collection` refusal).
* `for x in <boxed value>`, a String, ENV, a user object with its own `each`.
* value position (`for` answers its collection) — the existing `for_loop_value`
  refusal.
* `test_for_over_range_value` builds past the `for` and lands on the parked
  "exception class 'TypeError' has no Crystal equivalent to catch" refusal.

## Bugs this measurement caught before landing

1. `cr_for_bound_before` compared `x <= for_id`, so the `for` node's own index
   counted as an earlier binding and **suppressed every pre-declaration**
   (`undefined local variable or method 'pr' for top-level`).
2. The first `cr_for_read_after` used `nt_slots`/`nt_slot_count`, which do not
   exist in this tree (a fabricated API); the real walk is
   `nt_num_refs`/`nt_ref_at` + `nt_num_arrs`/`nt_arr_at`, and a parent-chain
   climb answers "outside the loop" far more cheaply.
3. A multi-target over a **scalar** element asserted `.not_nil!` on index ≥ 1,
   so `for a, b in 1..3` raised `NilAssertionError` where Ruby binds nil.
4. `for x, in [[1, 2]]` took the single-name path and bound the whole element.
5. An earlier `for` was treated as declaring the variable for the scope, which
   blocked the pre-declaration a later loop in the same scope still owed.
