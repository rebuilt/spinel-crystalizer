# 2026-11-21 — union-member store dispatch (phase n31)

Item: STATE `## NEXT` — the emitted-union MEMBER LIST for store sites
(BLOCKERS row: the `sp_store_any` survivors). Cheapest probe
`test/push_widens_through_boxed_and_sequence.rb`.

## Hypothesis

`z = [[1], "s", {}][k]` (dynamic index over a mixed literal) emits today as
`z = [[1_i64], "s", Hash(SpValue, SpValue).new][k]`, so Crystal types `z`
`Array(Int64) | String | Hash(SpValue, SpValue)` and `z.push(1, [2])` fails:
`no overload matches 'sp_store_any'` (the union has no single answer).
Ruby widens the ARRAY and raises NoMethodError on the String/Hash. If the
array MEMBERS of the literal take the boxed carrier (each array element
literal marked in `arr_box_lits` -> `Array(SpValue)`) and the store emits

    (<recv>).tap { |__spb| case __spb
    when Array(SpValue)
      sp_store_any(__spb, <arg>)   # one per arg
    else
      sp_nomethod_union("<name>", __spb)
    end }

the store compiles AND answers Ruby: Array widened, non-Array raises Ruby's
NoMethodError (`sp_nomethod_union` already renders it). A literal receiver
(`(log << :c; [9]).push([2])`) is the same rung with `case` omitted — the
whole receiver boxes and `tap` answers it (Ruby's push answers the array).

## Probe (hand-patch, before touching the emitter)

    bin/spinel --target crystal -S test/push_widens_through_boxed_and_sequence.rb \
      > /tmp/opencode/exp/n25/p2.cr
    ruby test/push_widens_through_boxed_and_sequence.rb > ref.out
    # hand-wrote the body: nested array members boxed, tap+case stores,
    # multi-value insert through sp_store_insert_ruby at pos+k
    crystal build --release -o p2.bin /tmp/opencode/exp/n25/p2.cr && ./p2.bin > got.out
    diff -u ref.out got.out     # clean — byte-identical to CRuby 4.0.9

## Findings that shaped the design

- `Array#insert` in Ruby 4.0 takes MULTIPLE objects (`insert(1, [7], 8)`
  inserts both; the `.expected` proves it). The gated
  `sp_store_insert_ruby(a : Array(SpValue), i, x)` already models the nil
  padding and the negative-index rule, so a k-th value emits at `i + k`
  (restricted to a non-negative INTEGER-literal index when k > 0 — with a
  negative start the padding arithmetic would drift).
- push/append/unshift/prepend/insert name no non-Array Ruby core class, so
  ANY non-array member may sit in the else arm. `<<` also lives on String
  and IO, so `<<` sites are claimed only when every non-array member is a
  kind Ruby answers NoMethodError for (Integer/Float/Symbol/bool/nil/Hash/
  Time/Range/Regexp).
- A program-defined method of the store name keeps the dispatch (`cr_any_method_named`).
- Marking requires each array member non-empty and splat-free (the boxed
  ArrayNode spelling needs `n > 0`); an empty member keeps the site refused.
- `sp_box` (unconditional prelude) carries array ARGUMENTS for unshift;
  `sp_store_any` boxes its own argument for push.

## Result

Landed as `cr_scan_store_box_widening` + a `cr_emit_store_box` arm of
`cr_emit_poly_call`, with the site gate split by a `need_widens` flag.

Target `test_push_widens_through_boxed_and_sequence`: BUILDFAIL → **PASS**,
eleven print lines byte-identical to CRuby 4.0.9 (`[1, 1, [2]]`, `[1, [3], 4]`,
`[2.5, ["a"], 1.5]`, `[1, [7], 8]`, the four sequence lines, `[[1], 2, "s"]`,
`[:a, :b, :c, :d, :e]`); the pinned `.expected` equals CRuby's answer, so the
corpus oracle agrees with no ARGV.

Manifest delta 12 rows (hash changes only, totals unchanged at 2,310 emitted /
6,849 refused): the target plus `test_array_empty_and_pattern`,
`test_array_local_append_prepend_widen`, `test_array_mutator_capture_widens`,
`test_array_push_lift_root`, `test_array_push_value_poly_elem`,
`test_bundle_int_a`, `test_concat_value_unheld_receiver`,
`test_hash_eq_empty_literal`, `test_int_array_foreign_values`,
`test_local_rebind_after_self_returning_mutator`, `test_tuple_elem_local` — the
programs whose local-or-literal store site the rung now answers instead of the
tap-store arm. All 12 re-ran through `scripts/crystal_corpus.sh`: **11 PASS /
1 BUILDFAIL**, i.e. ten baselined PASSes held (0 regressions, 0 new DIFF), the
target gained, and `test_array_push_value_poly_elem` stays BUILDFAIL one step
later (`Array(Int64)#<<` given `SpValue` — the container the value escapes into
is not a literal, so it has no member list). Gate green: agree=129 refuse=16
diverge=0, inventory clean at 34 rows. So the four-survivor row closes for the
literal-source shape only: the other three receivers (a user method's answer, a
nil-safe-nav read, a boxed hash's `keys`) are unchanged and stay parked.

Measured traps, both worth re-reading before extending the rung:

1. **Marking changes the answer to the marking question.** The scan marks the
   literal into `arr_box_lits`, after which `cr_store_box_foreign` reports "not
   foreign" (already widened), so an emitter that re-runs the full site gate
   declines and the old tap-store arm re-emits the broken call — visible as
   `((log << :e; c)).unshift([1], 2)`, `Array(SpValue)#unshift` given
   `Array(Int64)`. Split the gate (`need_widens`): the scan asks the widening
   question, the emitter trusts the registered call id plus the shape.
2. **A gated helper that raises a Ruby exception class needs its gate in the
   declaration list.** `sp_nomethod_union` raises `NoMethodError`, which the
   prelude declares only under `uses_step`/`uses_to_i_any`/`uses_mut_*`/…, so
   every program that emitted the helper died on `undefined constant
   NoMethodError` — including the union call arm that had used it for phases.
   `uses_nomethod_union` now joins that gate.

Ruby facts measured here: `Array#insert` takes SEVERAL values (4.0 inserts each
at consecutive positions) and the `.expected` proves it; `p` renders a boxed
carrier exactly like Ruby's array, so no rendering piece was needed; a Hash
literal member has no static type of its own, so `cr_store_box_raises` decides
`NK_HashNode`/`NK_KeywordHashNode` by node kind.

Harness fact: an emission-manifest row key is `test_<basename>`, so mapping a
manifest delta back to a subset list is `test/${key#test_}.rb` — a list built
from the raw key ("`test/test_x.rb`") runs to 12 bogus REFUSEDs.
