# 2026-11-23 (iteration 20): how a literal becomes the boxed carrier, and what `concat` needs

## Question

`test/array_concat_boxed_numeric_reads.rb` fails inside Crystal's `array.cr`
`copy_from`: `def f(a, b); a.concat(b); a end` is emitted unannotated, so Crystal
instantiates `a` from the call site, and a call site that passes a plain
`Array(Int64)` literal beside an `Array(SpValue)` local gives an `a` that cannot
`concat` the boxed one. Ruby widens the receiver in place. The fix shape is the
one iteration 884/703 use: build the CALL-SITE literal as the boxed carrier.
Which predicate tells me the *source* (`bi`) is already the carrier?

## Hypotheses, tested by printing at the emitter and in the pre-pass

1. *"A literal is emitted boxed iff `arr_box_lits` holds it or `cr_ret_poly_lit`
   is true."* **DISPROVED.** `ints = [1, 2, 3]` (with `ints[1] = nil`,
   `ints.shift`) is emitted `ints : Array(SpValue) = [sp_box(1_i64), …] of SpValue`
   while a pre-pass hooked after every boxing scan sees
   `in_set=0 retpoly=0`. Instrumenting the `NK_ArrayNode` arm showed it is never
   reached for that node: the LOCAL DECLARATION arm (≈line 46772, gated on
   `cr_literal_store_widens`, whose first reason is the analyzer's
   `LocalVar.poly_array_pin`) emits the declaration and its value itself.
2. *"Asking `cr_arg_is_poly_array_param` (the ArrayNode arm at 18733) is enough."*
   **DISPROVED** for the same reason — it holds only for a literal that is a
   direct argument of an `Array(SpValue)` parameter, which `ints` is not.
3. *"The four routes OR'd together is the emitter's answer."* **CONFIRMED**: with
   `arr_box_lits || cr_ret_poly_lit || cr_arg_is_poly_array_param ||
   cr_literal_store_widens(lit, name, lit)` all six call sites of the target emit
   `([sp_box(…)] of SpValue)`, `crystal build --release` succeeds, and the run is
   byte-identical to live CRuby 4.0.9 (`[0, nil, 3]`, `[0.0, nil, 3.0]`,
   `[0, "s", nil, 3]` twice).

## Supporting measurements

- Pre-pass order matters: hooked right after `cr_scan_array_store_boxing` the scan
  saw `in_set=0`; hooked after `cr_scan_store_box_widening` (line 51445) the
  registrations it depends on exist. `cr_scan_pin_flow`, `cr_scan_fill_boxing`,
  `cr_scan_slice_boxing` and `cr_scan_store_box_widening` all add to
  `arr_box_lits`.
- The ArrayNode arms run poly-argument → gap-argument (`of T?`) → carrier. So a
  source the nil-gap model owns is `Array(T?)`, which `concat` has no boxed-value
  overload for: `cr_arg_is_gap_array_param(src)` declines it. That is exactly
  `test/array_concat_boxed_into_nilable_number`, which stays BUILDFAIL at that
  seam (measured: its emission is unchanged by this rung).
- Emission blast radius: the manifest delta is **one** program out of 9,159
  (2,329 emitted / 6,830 refused, unchanged), so the gates
  (`cr_concat_carrier_uses_ok` for the parameter's other uses; a splat or
  mutable-String element; a source local whose write is not provably the carrier)
  hold. A 216-program `concat`/`push`/`unshift`/`insert`/`frozen?`/gap subset:
  3 forward steps, 0 regressions.
- Red herrings this turn spent time on and dropped: `frozen?` on a Time is
  ALREADY static `false` (iteration 480), so no arm was needed; a
  begin/ensure-tail extension of `cr_call_may_nil` produced a manifest delta of
  ZERO programs (corpus-dead) and was reverted; `test/ensure_retval_nil_slot.rb`
  refuses on `def self.` ivars, not on the ensure seam.

## Dead ends recorded earlier this turn (do not re-attempt)

- `sp_box` "cannot box" BUILDFAILs: four different value models, not one cluster.
- The numeric-operator family (12): seven fail inside Crystal's stdlib over five
  mechanisms.
