# 2026-11-02 — the boxed-hash single spelling: measured and REVERTED (no change)

Iteration 535. Frontier: STATE's item (2) — the two programs iteration 534's
lifted refusal exposed (`test_hash_one_class_values_param`,
`test_update_typed_and_boxed_param_sources`), i.e. a boxed value stored into a
typed hash / a String pushed into a typed array.

## What was measured

**1. Why 534's scan skipped `fill_sym`.** Instrumenting `cr_scan_hash_arg_boxing`
showed `fill_sym`'s parameter is `TY_POLY`, not `TY_POLY_POLY_HASH`: the method
has two call sites (a boxed `{}` and a concrete `{n: 8}`), and the unification
collapses the parameter to the poly SCALAR. Extending the scan to `TY_POLY` is
what makes the program build:

    before:  Error: expected argument #2 to 'Hash(Symbol, Int64)#[]=' to be Int64, not Sp_Box
    after:   builds, prints CRuby's first four lines, then

    Unhandled exception: no implicit conversion of Int64 into SpValue (TypeError)
      from sp_add_any  <- sp_add_any(n, 1_i64) in fill_add

**2. Boxing the operand does not work either.** `n = env["n"]` is an `SpValue`
when the caller's hash is the boxed carrier, so `sp_add_any(n, 1_i64)` has only
the generic `(x, y)` overload to match and raises. Emitting
`sp_add_any(n, sp_box(1_i64))` fixes THAT instantiation and breaks the other one:
the callee body is emitted once and Crystal monomorphizes it per call site, so
for a call site whose hash is concrete, `n` is `Int64` and `sp_add_any(Int64,
SpValue)` again matches only the generic. A union receiver must keep its raw
operand (that runtime dispatch is what makes Ruby's per-kind answer work), so the
two cases cannot share one spelling.

**3. A store-site refusal cannot see it.** The natural honest refusal ("a boxed
value stored into a Hash whose typed kinds cannot hold it") needs the value
expression to be recognisably boxed, but it is not: `env["content"] = Box.new(...)`
boxes the value because ANOTHER call site's carrier is boxed (`sp_hash_store_any`'s
argument emission). A predicate on the value node therefore never fires —
measured: neither program refused.

## Conclusion

Both programs need ONE emitted spelling for a poly-hash parameter (annotate it
`Hash(SpValue, SpValue)` and box every call site) instead of leaning on Crystal's
per-call-site monomorphization — the parked boxed-container model. Because the
fix is a model, not a locatable seam, the experiment was reverted; the tree is at
HEAD (no code change) and `BLOCKERS.md` records the measurement, the three
attempted predicates and the cheapest unblock.

Next item: the driver's next full run should confirm the adopted counts are
unchanged (PASS 1,476 / DIFF 85 / BUILDFAIL 313 / REFUSED 7,283); the remaining
frontier is the boxed-container model above, the ivar gap residual, and the
syscall/class-value singleton rungs.
