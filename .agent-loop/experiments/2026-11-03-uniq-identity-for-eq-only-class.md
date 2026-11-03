# 2026-11-03 — `uniq` on objects that override only `==` keeps both (1 DIFF→PASS)

## Item

`test_issue_2884` differed on one line:

```ruby
class Point
  def ==(o) = o.is_a?(Point) && @x == o.x     # no eql?
end
p [Point.new(1), Point.new(1), Point.new(2)].uniq.map(&:x)  # CRuby [1, 1, 2]
```

Ruby's `Object#eql?` is IDENTITY, so two equal-looking `Point`s are distinct
under `eql?` and `uniq` keeps both. The emitter routes a poly receiver's `uniq`
through `sp_uniq_eql`, whose `sp_eql` falls back to `==` — so it collapsed them.

## Experiment 1 — change `sp_eql`'s fallback (REVERTED)

Making the shared helper's fallback identity-based for `Reference` looked right
and fixed the target, but a corpus run over all 26 programs whose emission
changed showed THREE baselined PASS→DIFF regressions:

```
test_issue_3040                PASS -> DIFF   (true -> false)
test_regexp_eql_hash_by_source PASS -> DIFF   (true -> false)
test_struct_value_equality     PASS -> DIFF   (true -> false)
```

Crystal `Regex` and the emitted Struct are `Reference`s too, and a class that
DOES define `eql?` must keep its own answer — none of which the generic helper
can see. Reverted.

## Landed — the call-site form only

An arm for `uniq` whose receiver is an ARRAY LITERAL of `<UserClass>.new(...)`
calls, all the same class, where that class:

- is not a Struct/Data (a value type keeps Ruby's value `eql?`), and
- defines no `eql?` in its chain (that is its own decision).

Such a call emits the gated `sp_uniq_ident`, which dedupes by `object_id`
(identity) — Ruby's rule for a class that overrides only `==`.

## Measured

Manifest delta is exactly ONE program. Through the corpus harness it goes
**DIFF→PASS** (byte-identical to CRuby) and the three programs that the reverted
helper change had broken are PASS again.
