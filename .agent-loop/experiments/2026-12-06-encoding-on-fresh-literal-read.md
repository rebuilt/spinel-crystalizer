# n299 — `encoding` on a value read out of a fresh array literal

Item: `test/encoding_inspect_binary`, n297's first `String#b` exposure. The
program emits at HEAD and fails `crystal build`:

```
In a.cr:1869:5
 1869 | p(e.encoding())
Error: undefined method 'encoding' for Int64 (compile-time type is (Int64 | SpStr))
```

`e = ["".b, 1][0]` is Ruby's way of spelling a union-typed value; the `b`
result is the emitted `SpStr`, and the `encoding` arm asks
`cr_str_enc_name` (src/codegen_crystal.c:42518), whose walk covers a literal,
a Symbol, a single-write local, `b`/`dup`/`clone`/`freeze`/`encode`, a
`pack` with non-U directives and `String.new`/`allocate` — but not a
constant-index read of an array literal, so it answers NULL and the call falls
through to the plain method call on the union.

## Hypothesis

The read `[e0, e1][0]` of a FRESH array literal is exactly `e0` at run time
(nothing else holds the literal, so nothing can mutate it first), so the
walk can answer the selected element's encoding. The fold drops the receiver
expression, so the claim must be limited to the case where the read is the
local's own write (`e = [...][0]`, then `e.encoding`): there the emitted
program still evaluates the read and only the local READ is dropped.

## Discriminating experiment (hand-patch, before any source change)

```
bin/spinel --target crystal test/encoding_inspect_binary.rb -S > a.cr
sed 'p(e.encoding())' -> 'p(SpEncoding.new("ASCII-8BIT"))'
    'p(e.encoding().inspect())' -> 'p(SpEncoding.new("ASCII-8BIT").inspect())'
crystal build -o b.bin b.cr        # builds clean
./b.bin > got.out; diff -u test/encoding_inspect_binary.rb.expected got.out
```

Result: **byte-identical** (rc 0, empty diff). n861's `SpEncoding` already
renders `#<Encoding:BINARY (ASCII-8BIT)>`, its `inspect`/`to_s`/`==` and the
constant arm cover the rest of the program; the only missing piece is the
static answer for the read. Hypothesis confirmed.

## Which other programs the same rung could reach

78 REFUSED programs mention `.encoding`; the `SPINEL_CRYSTAL_WHYS=1` census
over them (dir `/tmp/opencode/exp/n298/whys`, distinct-reason counting) shows
four whose SOLE obstacle is `encoding`, each a different rung:

- `encoding_ascii_compatible` — `Encoding#ascii_compatible?` on a value read
  out of a mixed literal: the union-member dispatch (parked).
- `poly_string_encoding` — also `h["k"].encoding` and `def enc_of(v) =
  v.encoding.to_s`, a POLY receiver: the parked poly dispatch. This rung moves
  it to a later reason, not to PASS.
- `string_empty_constructor_encoding` — `klass = String; klass.new.encoding`:
  the class value (parked).
- `string_plus_encoding_ascii_only_binary` — `+`'s encoding choice between two
  operands: a separate rung.

So the honest gain here is the one BUILDFAIL.

## Decision

Implement the arm inside `cr_str_enc_name`, gated on the walk having arrived
from a local read (a `held` flag threaded through the recursion): the fold
then drops nothing but that read. The inline form
(`p ["a", 1][0].encoding`) keeps its named refusal because folding it would
drop the literal's own evaluation. Same fresh-literal/constant-index shape and
negative-index rule as `cr_fresh_read_symbol` (:20617).
