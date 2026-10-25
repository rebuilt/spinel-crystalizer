# 2026-10-25 — poly `.round(<=0)` answers an Integer

- Date: 2026-10-25 (iteration 29)
- Corpus key / file: `test_issue_2926` (DIFF, core-semantics)
- Hypothesis: one numeric-arm miss on a widened receiver.
- Cheapest discriminating test: emit/build/diff the target.

## Evidence

Only `x.round(-1)` diverged (`10.0` vs Ruby's `10`), where `x` is a widened
value (a float array sum). Emitted:

```
p(x.round(-1_i64))
```

A *statically* Float receiver takes the existing arm, which appends `.to_i`
(`1.5.round(-1).to_i`); a `TY_POLY` receiver fell to the generic call and kept
Crystal's Float answer. Ruby's `Float#round(ndigits <= 0)` returns an Integer.

The probe also found a second, latent difference: Crystal's `round(n)` defaults
to **ties-EVEN** (`25.0.round(-1)` is `20.0`), while Ruby rounds ties away from
zero (`25.round(-1)` is `30`). `round(n, mode: :ties_away)` matches Ruby.

## Change

A `round` with one **literal non-positive** ndigits on a `TY_POLY` receiver
emits `sp_round_neg(x, n)`, a tag-dispatching helper appended only when used:

```crystal
def sp_round_neg(x : Int64, n : Int64) : Int64
  sp_int_round(x, n)
end

def sp_round_neg(x : Float64, n : Int64) : Int64
  x.round(n, mode: :ties_away).to_i64
end

def sp_round_neg(x : SpValue, n : Int64) : Int64
  case v = x.raw
  when Int64   then sp_int_round(v, n)
  when Float64 then v.round(n, mode: :ties_away).to_i64
  else raise ArgumentError.new("undefined method 'round'")
  end
end
```

Statically Int/Float receivers keep their existing arms.

## Result

- Target: DIFF → **PASS** (all four lines; `5.5`, `5.86`, `10`, `12300`).
- Manifest changed for exactly one program — the target.
- 4-file subset: 1 PASS, 3 REFUSED (unchanged).

## Follow-up

The statically-Float arm still uses Crystal's ties-EVEN `.round(n)` (e.g.
`2.5.round` answers 2.0 where Ruby answers 3). A separate fix should pass
`mode: :ties_away` there too; it was not landed here to keep this iteration's
blast radius measured.
