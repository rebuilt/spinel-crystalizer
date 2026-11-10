# 2026-11-10 — a rescue variable read outside its clause (and the cause chain)

Item: M3, iteration 867. Frontier: `read before assignment to local variable 'f'`
(`test_exception_reraise_not_own_cause`).

## Measured shape

```ruby
begin
  begin
    raise "named"
  rescue => f
    raise f
  end
rescue => e
  p [e.equal?(f), e.cause.nil?]   # f is the INNER clause's binding
end
```

Ruby's locals are function-scoped, so a rescue clause's binding survives the
`begin`; Crystal's `rescue f` binding is clause-scoped and the later read is
"read before assignment". A probe showed the exact fix: declaring the local
before the begin (`f = nil`) keeps the clause's binding assigning the SAME local
(`typeof(f)` is `Exception | Nil`, and `f.message` inside the clause still
narrows).

## Change

`cr_rescue_read_outside` walks the parent map (and the scope) to find a read of a
clause's bound name outside that clause (the enclosing body, a sibling clause,
the else/ensure); such a name is declared `name = nil` before the begin.

## Result

The "read before assignment" error is gone (the target now emits `f = nil` /
`e = nil` before the begins). Manifest delta is 58 programs, ALL of them re-run
through the corpus harness: no PASS regression, no status change (the only
transition row is iteration 865's). The target now stops on the NEXT seam, which
is measured and parked: **Crystal's `Exception#cause` is always nil** — a probe
shows `begin; begin; raise "first"; rescue; raise "second"; end; rescue e; p
e.cause` prints nil, where Ruby answers the handled exception. Reproducing Ruby's
cause chain needs: a gated `SpCause.last` slot set at rescue-clause entry, a
`sp_cause` property on `Exception`, every NEW-exception raise wrapping
`sp_raise_cause(e)` (guarded so re-raising the same object adds no self-cause),
and the `cause` read routed through it — the next item.

Counts at HEAD unchanged: PASS **1,784**, DIFF 32, EXITDIFF 2, BUILDFAIL **185**,
REFUSED **7,156** (9,159 programs). The next full run must re-baseline for both
this step and iteration 866's prelude overloads.
