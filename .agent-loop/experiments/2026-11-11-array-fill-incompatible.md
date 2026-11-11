# 2026-11-11 — `Array#fill` with a value of a foreign element kind (iteration 902)

Item: `test_array_fill_incompatible` (baseline BUILDFAIL).

## Hypothesis

`p [1, 2, 3, 4, 5].fill("x", 1, 2)` reaches Crystal's native
`Array(Int64)#fill` (BUILDFAIL: `expected argument #1 ... to be Int64, not
String`) because the `odd_fill` routing gate only inspects the OFFSET/LENGTH
kinds, not the VALUE's kind against the element type. Ruby widens the array in
place; the emitted representation must therefore be the boxed carrier
`Array(SpValue)`, and the call must go through `sp_arr_fill`, whose
`sp_fill_elem(a : Array(SpValue), v)` arm already boxes the value.

## What the emitter emitted before the change

```
p([1_i64, 2_i64, 3_i64, 4_i64, 5_i64].fill("x", 1_i64, 2_i64))     # BUILDFAIL
p(sp_arr_fill([...], "x", (1_i64..3_i64)))                         # Range arm; the helper's
                                                                   # generic sp_fill_elem stores
                                                                   # "x" into Array(Int64) -> BUILDFAIL
p([1_i64, 2_i64, 3_i64].fill(9_i64))                               # compatible: correct
a = [1_i64, ...]; a.fill("y", 2_i64, 1_i64)                        # BUILDFAIL
p(["a", "b", "c"].fill("z", 1_i64))                                # compatible String array
```

So three of the five lines failed for the same reason, and the Range line
already routed to `sp_arr_fill` but with a concrete `Array(Int64)` receiver.

## Measured mechanism

`cr_recv_pin_kind(recv) == 1` (a value the analyzer pinned boxed) already routes
to `sp_arr_fill`, and `sp_arr_fill` + `sp_fill_elem` need no change. What was
missing is the SPELLING OF THE LITERAL: an `Array(SpValue)` receiver must be
built as `([sp_box(1_i64), ...] of SpValue)`, which `arr_box_lits` already
produces for a literal id (the `[]=` widening vocabulary from iteration 884).

## Implementation

* `cr_fill_recv_lit(g, recv)` — the array literal a fill receiver is (through a
  parenthesised sequence), or the literal a local's only write is.
* `cr_scan_fill_boxing(g)` — for every blockless `fill` with 1..3 arguments
  whose receiver resolves to such a literal, mark the literal in `arr_box_lits`
  when the value's token (`cr_scalar_elem_token`) differs from the literal's
  element token (`cr_arr_elem_token`) and is not MIXED. A mutable-String value
  is skipped (`test_array_fill_string_alias` would otherwise build a carrier
  that COPIES the handle; that is the shared-handle rung), following a local's
  single write because `spstr_locals` is filled at emission time.
* `cr_fill_recv_boxed(g, recv)` — reads the mark back, and the fill emission
  adds `|| boxed_fill` to the `sp_arr_fill` routing condition. The one-argument
  refusal arm (value of a different element kind) now skips a boxed receiver,
  so a one-argument foreign fill also lands (probed: `[1,2,3].fill("x")` and
  `a = [1,2]; a.fill("z")` both byte-identical to CRuby).

## Result

`test/array_fill_incompatible` BUILDFAIL→**PASS**, byte-identical to CRuby
(`[1, "x", "x", 4, 5]`, `[1, "x", "x", "x", 5]`, `[9, 9, 9]`,
`[1, 2, "y", 4, 5]`, `["a", "z", "c"]`).

Manifest delta over 9,159 programs is exactly that one program. A 40-program
`*fill*`/array subset run reports 12 PASS / 28 REFUSED, the only transitions
being the target and iteration 900's `test_array_fill_offset_check` (its
baseline row predates 900). Emitted/refused totals: 2,009 / 7,150 (unchanged).
Gate green; the DIFF inventory is unchanged (no new DIFF).
