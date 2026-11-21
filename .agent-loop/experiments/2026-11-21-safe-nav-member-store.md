# 2026-11-21 — safe navigation on the union-member store rung (phase n32)

Item: NEXT (1), the emitted-union member list, second slice. Named probe:
`test/safe_nav_push_nil_array.rb` (`n&.push`, `n&.<<`, `n&.unshift` over
`Array | nil`).

## Hypothesis

n31's rung (`cr_scan_store_box_widening` / `cr_emit_store_box`) claims a
`<<`/`push`/`append`/`unshift`/`prepend`/`insert` site whose receiver is, or
reads out of, an array literal, and emits

    (<recv>).tap { |__spsb| [case __spsb …] }

The scan never asks whether the site is a `&.` call, so a safe-nav store site
gets the SAME spelling: `tap` runs for nil, so the arguments are evaluated, the
store is attempted, and for a nilable receiver there is no `sp_store_any`
overload at all — a build error, and where a `nil` member reaches the `case`
the `else` arm raises `NoMethodError` where Ruby SKIPS the call and answers nil.

## Experiment 1 — does the rung fire on a `&.` site? (it does)

```sh
printf 'i = 0\nn = [[1,2],["a","b"]][i]\nn&.push("c")\np n\n' > e.rb
bin/spinel --target crystal -S e.rb | sed -n '/^i = /,+3p'
```

HEAD before the change:

    n = [([sp_box(1_i64), sp_box(2_i64)] of SpValue), …][i]?
    (n).tap { |__spsb| sp_store_any(__spsb, "c") }        # crystal build: ERROR

`n` is `Array(SpValue) | Nil`, so `tap` yields the union including `Nil` and
neither `sp_store_any` overload matches. With `nil` as a literal member
(`[[1,2],["a","b"],nil][i]`) the `case` fires and `sp_nomethod_union("push",
nil)` raises where Ruby answers nil. Both are divergences, not refusals.

## Experiment 2 — the rewrite is expressible (probe .cr, run and diffed)

`try` is Crystal's `&.`: defined on `Nil` to answer nil and on everything else
to yield the value, so it is also correct for a NON-nilable receiver (the same
rewrite the emitter already uses at its generic safe-nav path). The store's
answer must stay the receiver, so `tap` goes inside:

    (<recv>).try { |__spsn0| __spsn0.tap { |__spsb| case __spsb … end } }

`crystal run` of the hand-written probe printed `[1, 2, 9]` for both a
non-nilable and a nilable union receiver — byte-identical to `ruby -e` of the
same shape. After the change the two probes (e.rb, f.rb above) build and their
output matches CRuby.

## Experiment 3 — the named probe needs a hop the rung cannot walk

`safe_nav_push_nil_array.rb` never reaches the rung at all: its store receiver
is `n = mk(false, arr)` with `def mk(f, v) = f ? v : nil` and
`arr = sp_masgn_at(pair, 0)`. `cr_store_box_lit` follows a local's single write
to the `mk` CALL and stops (no literal, and the `[]` arm only accepts a
non-literal index), so the emitted site is the older `sp_store_any` arm and the
first build error is unchanged:

    expected argument #2 to 'sp_store_any' to be Array(Int64), not
      (Array(Array(Int64)) | Array(Float64) | Array(Int64 | String) | … )

The members of that union are literal arrays two hops away (the outer literal's
pair elements' element 0), reached through a user method's parameter. Tracing
them is the analyzer member list already parked in BLOCKERS (row 2026-11-21,
"The `sp_store_any` cluster's four survivors"), not this slice. The program
stays BUILDFAIL, at the same error, before and after this change.

## Corpus reach

Only 8 corpus programs use `&.` on a store name
(`boxed_safe_nav_dispatch_mutator`, `c_compile_gaps`,
`safe_nav_chain_receiver_once`, `safe_nav_push_nil_array`,
`safe_nav_string_bang_arg_runs`, `safe_nav_string_mutator_statement`,
`safe_nav_string_mutator_user_override`, `step_prelude_order`); seven are
REFUSED at an earlier obstacle and the eighth is the probe above, which the rung
never claims. The emission manifest over all 9,159 programs is the measurement
of the change's reach (it changed nothing — see the commit).

## Conclusion

Land the `try` wrapper: it is the rung's own missing safe-nav arm, it turns a
build error and a wrong raise into Ruby's skipped call, and it is corpus-neutral
(no program emits a rung-registered `&.` site today). `safe_nav_push_nil_array`
is NOT bought by it: its blocker is the member list through a user-method hop,
recorded in BLOCKERS.
