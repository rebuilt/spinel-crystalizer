# 2026-12-07 — the poly-array ivar slot takes the boxed carrier (n310)

Item from `## NEXT`: `an instance variable with a poly/unknown type` — 122
programs whose SOLE obstacle is that refusal. The `.cr` is classified by a
temporary print at the refusal site (`CR_DBG_IVAR`, since removed): 56 are
`TY_POLY` slots that fail `cr_ivar_reads_safe` (the boxed-slot model), 22 are
`TY_POLY_ARRAY`, 12 `TY_POLY_ARRAY` with an unsafe read, the rest scattered.
The `TY_POLY_ARRAY` bucket is the one the emitter can already spell: the boxed
carrier `Array(SpValue)` the empty-literal pin (`cr_ivar_empty_pin`) uses, with
`cr_emit_carrier_store` / `cr_emit_boxed` / `sp_boxed_arr` writing it.

## Hypothesis

A `TY_POLY_ARRAY` ivar is Ruby's general Array, so declaring it as the boxed
carrier and boxing each element is the same rung the empty-literal pin already
lands; the pin is consulted by the declaration, the write, the element read and
every store, so they cannot disagree.

## Experiment 1 — the general relaxation (measured, REJECTED)

Drop the `cr_ivar_set_targeted` gate from `cr_ivar_empty_pin`'s poly-array arm
(keeping `!cr_ivar_gap_pinned`, which protects the nil-gap `Array(T?)`
spelling).

```sh
make -j24 bin/spinel
bash scripts/crystal_emission_manifest.sh generate   # delta: 49 programs, ALL newly emitted
bash scripts/crystal_corpus.sh /tmp/opencode/pa49.txt /tmp/opencode/pa49b 12
```

Result: 2,878 -> 2,927 emitted; 49 programs newly emitted, ZERO previously
emitted programs changed bytes (so no baselined PASS could regress). Verdicts:
**11 PASS / 8 DIFF / 30 BUILDFAIL.** 8 hidden divergences make it unlandable:
`array_eq_to_ary_operand`, `case_when_typed_eq_identity`,
`comparable_non_numeric_cmp_called`, `gem_version_compare`,
`gem_version_ruby_4`, `rb_equal_identity_first`, `send_arm_nullable_number`,
`send_name_from_container`.

Two causes, both read off the diff:

* **the carrier is a copy.** `@log = log` (a parameter, an attr writer, a
  Struct/Data member the synthesized constructor fills) stores an EXISTING
  object; Ruby keeps one object, the carrier built element-wise keeps two, so
  `test_case_when_typed_eq_identity` prints `[:pa, 1]` where CRuby prints
  `[:pa, 0]` and `test_comparable_non_numeric_cmp_called` prints `[]` where
  CRuby prints `[:cmp]`. The `gem_version_*` pair has no `@x =` node at all —
  the value comes from the constructor, which is the same aliasing case.
* **a boxed name at `send`.** `@plan = [:op_read, :op_fetch]` boxes the
  Symbols, and `send`'s name test only knew String/SpStr/Symbol, so the
  program died with `:op_read is not a symbol nor a string`.

## Experiment 2 — freshness gate (LANDED)

`cr_ivar_writes_all_fresh(g, name)`: the slot takes the carrier only when the
program has at least one `@name = value` and EVERY one of them evaluates to a
fresh `NK_ArrayNode` (or nil) through a parenthesised sequence. A literal write
builds the carrier in place — nobody else holds the object, so Ruby's identity
through the slot is intact; a write of an existing object keeps today's named
refusal.

Result: manifest delta 30 rows = 18 newly emitted + 12 changed bytes (the
`send` change below touches the dyn-send programs). Over those 30:
**18 PASS / 12 BUILDFAIL, 0 DIFF, 0 regressions** — the 12 changed hold their
baseline verdicts (11 PASS + `str_param_borrow` BUILDFAIL).
Gains: `box_unbox_local_assign_cond`, `index_store_stmt_receiver_first_poly`,
`inherited_ivar_late_widen_layout`, `ivar_array_foreign_push_shapes`,
`ivar_array_pushed_via_singleton`, `send_arm_nullable_number`,
`send_name_from_container`. Exposures (REFUSED -> BUILDFAIL, each at its next
seam): `byref_param_captured_by_lifted_block`, `cls_fact_merge_into_receiver`,
`gc_root_ptr_array_literal`, `ivar_array_push_foreign_elem`,
`map_bang_element_kind`, `members_class_method_boxed`,
`obj_array_param_pushes_two_classes`, `object_array_iterators`,
`poly_container_stores_own_element`, `poly_count_arg_root`,
`poly_index_range_typed`.

Six of experiment 1's eleven PASSes were arg-write shapes the freshness gate
drops (`@args = args`, `@steps = steps`, …): recovering them needs the write to
be provably fresh AT THE CALL SITES, i.e. the same per-call-site question the
parameter model asks — not this turn's rung.

## Experiment 3 — the boxed name at `send` (LANDED, two traps)

`send`/`public_send` lower to a name `case` (String / SpStr / Symbol, else
Ruby's TypeError). Adding a `when SpValue` arm makes the boxed Symbol visible.

* First spelling, `(case recv.raw when String then recv.raw …)`:
  `expected argument #1 to String#+ to be String, not (Bool | Float64 | …)` —
  narrowing applies to the TEMP, not to a fresh `.raw` call, so the arm's type
  was the whole `Raw` union. The raw must be BOUND: `when SpValue then
  (begin __spdsq = recv.raw; case __spdsq … end end)`.
* Second trap: the error text inside the assignment's own `case` must inspect
  the NAME VALUE, not the variable being assigned — `#{__spdsn0.inspect}` in
  `__spdsn0 = case …` is `can't use variable name '__spdsn0' inside assignment
  to variable '__spdsn0'`, which broke all ten dyn-send PASSes until the
  `printf` argument was corrected back to the raw.

With both fixed, `send_arm_nullable_number` and `send_name_from_container` are
PASS byte-identical to CRuby.

## Conclusion

Landed: the freshness-gated `TY_POLY_ARRAY` carrier pin + the boxed `send`
name — **+7 PASS, +11 REFUSED->BUILDFAIL exposures, 0 DIFF, 0 PASS
regressions.** The aliasing condition (every write fresh) is the sound half of
the boxed-slot model for array carriers; the `TY_POLY` slot half (56 programs)
and the call-site-fresh half (6 more) are the remaining work.
