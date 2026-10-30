# Array slice assignment `a[start, len] = value` (iteration 284)

## Hypothesis

The frontier's top item: `Array#[]=` in its three-argument form (5
sole-obstacle programs). Ruby's `a[start, len] = value` replaces `len` elements
at `start` with `value`, or with `value`'s ELEMENTS when it is an Array; the
emitter only claimed the two-argument (single index / range) form, so the
three-argument stores were refused by the generic name gate.

## Probe (CRuby 4.0.6 vs Crystal 1.21)

Crystal's `Array#[]=` already has both splice overloads
(`(start : Int, count : Int, values : Array(T) | T)` and the Range twin) and
returns the value, as Ruby's does. A 17-case battery agrees on every value
except two edges:

```
start > size   Ruby pads nil ([1,2,3,nil,nil,9]); Crystal raises IndexError
count < 0      Ruby raises IndexError("negative length (-1)");
               Crystal raises ArgumentError
```

Both padded-nil and a value that widens the array (Ruby grows it, e.g.
`[1,2,3]; a[1,1] = ["s"]`) need a nilable/mixed element type this backend does
not model, so those stay refused; the negative count is repaired by a
`sp_splice_count` guard that raises Ruby's IndexError first.

## Result

The three-argument arm emits the native Crystal store with the count through
`sp_splice_count` when the receiver is a concrete Array and the value fits its
element type (an empty `[]` value is spelled `Array(<elem>).new`). A widened
`Array(SpValue)` receiver, an element-kind mismatch, a value that may be nil,
and an array-valued splice on a receiver whose type is not statically known are
named refusals (the last two previously shipped the raw `.[]=` form, which the
Crystal compiler rejects). The two-argument store with a value that may be nil
is also a named refusal now (`a[0..0] = n` on an `Array(Int64)` cannot hold the
nil Ruby splices in).

Measured over the 56 programs with a three-argument store:

```
REFUSED -> PASS    test_array_splice_kinds
BUILDFAIL -> REFUSED  test_poly_splice_param_widens_caller
```

The other four sole-obstacle programs stay refused: their RHS is an object with
`to_ary`, their receiver is a widened poly local, or their value may be nil.
No PASS lost; the manifest delta is that NEW-EMIT, three CHANGED poly-splice
programs (still BUILDFAIL) and the one NOW-REFUSED. Expected at HEAD:
**PASS 1,164**, DIFF 57, BUILDFAIL 317, REFUSED 6,399.
