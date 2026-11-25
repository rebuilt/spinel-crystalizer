# 2026-11-25 (iteration 69): the boxed `==` — a boxed element read compared natively

## Question

`kept[0] == x` over a boxed carrier emits the NATIVE `SpValue == Array` and answers
**false where CRuby answers true** — the silently-wrong one of the three equality
seams `2026-11-25-eql-ident-unwrap-spbox.md` left. That note measured it as an
EMISSION-side gap (the `==` arm does not route the pair through a helper), not a
missing hop inside `sp_eql`/`sp_ident`. Two questions:

1. Does the pair's answer move when each side is unwrapped (n94's two lines)?
2. Which corpus program reaches the seam, so the step can be budgeted?

## Step 1 — the probe (`/tmp/exp/inc69/eq2.rb`)

```ruby
def mklist(n) = [n, n + 1]
kept = []; x = mklist(1); kept << x; kept << :tag
p kept[0] == x
p x == kept[0]
p kept[0] != x
p kept[0].equal?(x)
```

| line | CRuby | emitted at HEAD | emitted, hand-patched |
|---|---|---|---|
| `kept[0] == x`     | true  | false | **true** |
| `x == kept[0]`     | true  | false | **true** |
| `kept[0] != x`     | false | true  | **false** |
| `kept[0].equal?(x)`| true  | true  | true (n95's `sp_ident` hop already fixed it) |

Emission: `p(kept[0_i64]? == x)`, `p(x == kept[0_i64]?)`, `p(kept[0_i64]? != x)` —
Crystal's generic `Object#==(other)` fallback (`false`) answers every pair, both
orders. The hand patch routed all three through `sp_val_eq(L, R)`:

```crystal
def sp_val_eq(a, b) : Bool
  __x = a
  __x = __x.raw if __x.is_a?(SpValue)
  __x = __x.val if __x.is_a?(SpBox)
  __y = b                              # same two lines
  __y = __y.raw if __y.is_a?(SpValue)
  __y = __y.val if __y.is_a?(SpBox)
  ... nil / String+SpStr / per-class / Array / Hash / numeric / Symbol / Bool / Time
end
```
and the four lines came out byte-identical to CRuby (`/tmp/exp/inc69/gotp.out`).

## Step 2 — census over the emitted set (`20261125-054408/work`)

24 sites across 16 emitted programs compare a nil-tolerant index read with
`==`/`!=`; the read is the LEFT operand at 13 of them and the right at 11.
Every one of them but one reads a CONCRETE carrier (`Array(Int64)`, `ENV`, a
String, a `Hash(Symbol, Time)`, …) where the element's emitted type is not an
`SpValue`, so the native compare is already Ruby's answer — 15 of the 16 files are
baselined PASS. **Exactly one corpus program hands a boxed `SpValue` to `==`:**

* `test_issue_3148` (currently DIFF, inventory row `boxed-slot structural`):
  `unless obj.add(Crash.new()) == obj.foo()[0_i64]` — `foo` answers
  `Array(SpValue)`, so the read is `SpValue(SpBox(Crash))` against a plain
  `Crash`: Crystal false, Ruby true, and the `unless` therefore RAISES. That is
  why the run's `got.out` is empty where CRuby prints `false / 1 / ok`.

## Step 3 — hand-patch of the corpus program (`t3148p.cr`)

Both `==` guards (`Crash` and `Sp_Box`) stop firing once the pair is unwrapped —
the boxed-slot divergence is gone. The program then dies one line later:

```
Unhandled exception: Index out of bounds (IndexError) ... in 'main'
```

at `first = arr[0_i64]` with `arr = []` — Ruby answers **nil** for that read and
the emitter spells it raw because the local is never read again (so the nil-use
tally never sees an unsafe use). **So the `==` rung alone is a 0-PASS step**:
`test_issue_3148` stays DIFF with its cause moved from the boxed compare to the
parked past-the-end nil read (iterations 592/604/607).

## Design decision: a gated `sp_val_eq`, not `sp_cmp_any(a, b) == 0`

Ruby's `==` is defined on every object; `<=>` is not. Reusing the comparator would
answer **false for a Hash, a Struct, a MatchData** and for any class that defines
`==` without `<=>` — all pairs Ruby says true. So the helper is its own dispatch,
in the shape of `sp_rel_any` (n922) / `sp_count0` (787) / `cr_emit_eqq_poly`:
one `if __x.is_a?(C) && __y.is_a?(C)` arm per top-level program class, using the
class's own `==` when it defines one with an untyped parameter, Crystal's
synthesized value equality for a Struct (`is_data`, whose `==` the analyzer never
sees as a scope), and Ruby's `Object#==` identity (`same?`) otherwise — which
also removes Crystal's ivar-comparing `Object#==(other : self)` for a class that
defines no `==`. Exception-derived classes are skipped: the emitter already gives
them Ruby's message-comparing `==` (`sp_exc_eq`, iteration 519) and a `same?`
arm would shadow it. A pair no arm names falls through to `false`, which is
exactly what the site emits today, so no arm can regress a baselined answer.

Spelling choice: `x = x.raw if x.is_a?(SpValue); x = x.val if x.is_a?(SpBox)`
(n94/n95), **not** `sp_dig_step`'s `x.responds_to?(:val)` — the latter hops any
user object that happens to define a `val` reader, which is a value the emitter
does not own.

## Conclusion

Land the emission arm: `==`/`!=` with one operand that emits a boxed `SpValue`
(a boxed local/ivar read, or an element read of a container the emitter spells
`Array(SpValue)`) routes both operands through the gated `sp_val_eq`, emitted
only when used. Expected: manifest delta = `test_issue_3148` plus whatever
concrete-carrier site the gate also claims (measured, must stay PASS), **0 PASS,
0 regressions**; the `test_issue_3148` inventory row stays (its divergence now
belongs to the nil-extension rung, which is the next item for that program).
