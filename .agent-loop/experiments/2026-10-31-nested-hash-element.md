# A nested hash-element read: the assert regresses two PASSes (iteration 338)

## Probes

Two clusters were probed on the run `20261030-235837` survey.

### `Array#concat` element-type mismatches (5 programs, the largest cluster)

All five fail inside Crystal's stdlib: `(@buffer + index).copy_from(other
.to_unsafe, other.size)` — `Array(Int64).concat(Array(Int64 | Nil))`. Iteration
336 fixed the LITERAL-receiver case by widening the literal. The other four
reach concat through PARAMETERS (`def feed(into, bytes); into.concat(bytes)`),
so the element types are known only to Crystal's monomorphization — no static
gate can see the mismatch, and widening the receiver is the parked
nil-extension rung. A refusal arm keyed on `comp_ntype` does not fire (probed:
all four keep zero refusal reasons). Not landable.

### `undefined method '[]?' for Nil` (nested hash element)

`box[1]["k"]?` where `box[1]` is `Hash(String, String) | Nil`: Ruby raises
NoMethodError when the ELEMENT is nil, but the emitted `[]?` (chosen because the
whole read sits in a nil-tolerant `p(…)`) needs a non-nil receiver. Asserting
the receiver (`box[1].not_nil!["k"]?`) compiles and lets the program run on, but
measured over its 100-program manifest delta it REGRESSES two baselined PASSes
(`test_int_hash_missing_nil_check`, `test_typed_hash_missing_returns_nil`):
those reads are nil-tolerant precisely because Ruby answers nil there, so the
assert changes an answer. The distinction needs the nil-flow-through-methods
model (a method whose body reads a nilable ivar answers nil), which is parked.
Reverted.

## Result

No source change. Counts hold: PASS 1,242 expected, DIFF 66, BUILDFAIL 326,
REFUSED 6,303.
