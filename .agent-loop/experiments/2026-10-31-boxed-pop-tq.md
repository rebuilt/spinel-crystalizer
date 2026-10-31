# A `T?` pop/shift helper: the nil-use tally does not see the declaration path (iteration 353)

## Hypothesis

`sum += items.pop` on a concrete `Array(Int64)` fails because `sp_arr_pop`
always answers a boxed `SpValue`. The measured plan: emit a conditional
`sp_arr_pop2(a : Array(T)) : T?` (`a.pop?`) for a CONCRETE typed array (keeping
the unconditional SpValue helper for the boxed carrier), and let the nil-use
tally assert the operand (`item.not_nil!`).

## Experiment

The helper and the call-site switch work: the emitted program uses
`item = sp_arr_pop2(items)` and the conditional helper is appended. `pop`/`shift`
were also added to `cr_value_maybe_nil`'s name list (Ruby's pop IS nil on
empty). The build still fails at `sum += item` with
`expected argument #1 to 'Int64#+' to be Int64, not (Int64 | Nil)`: the local
`item` was NOT registered in `nilable_locals`, so the operand emitter never
added `.not_nil!`.

Reason: `item = items.pop` inside the loop is a DECLARATION (first binding), and
the declaration wedge returns before the registration block that consults
`cr_value_maybe_nil` (that block is on the plain-rebind path). The fix therefore
needs the nilable registration in the declaration wedge too — a second, separate
change.

## Result

Reverted (the helper alone converts nothing: `test_bundle_classd_51` still does
not build). Recorded so the rung can be picked up with both halves: the `T?`
helper (measured working) and the declaration-path nilable registration.
Counts hold: PASS 1,243 expected, DIFF 66, BUILDFAIL 316, REFUSED 6,312.
