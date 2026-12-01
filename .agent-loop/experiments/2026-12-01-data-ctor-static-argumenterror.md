# Data constructor: statically invalid shapes are Ruby's ArgumentError (phase n182)

## Hypothesis

`test/data_new_validation.rb` refuses only on `P.new(x: 1, y: 2, z: 3)` ("a
keyword-argument hash in a positional position"), but ALL FOUR of its calls are
statically invalid in CRuby and the program rescues `ArgumentError` at each
one. The emitter already has the Data constructor arm
(`src/codegen_crystal.c`, `cr_emit_call_special`, ~42306) which emits
`P.new(x: 1, y: 2)` for a well-formed literal keyword list; every other shape
falls through to the generic argument emission, which either refuses (a keyword
hash in a positional position) or emits a call Crystal rejects at COMPILE time
(`wrong number of arguments for 'P.new'`).

## Measured CRuby 4.0.9 answers (probed; `test/*.expected` is the oracle)

```
P = Data.define(:x, :y)
P.new(1)                 ArgumentError: missing keyword: :y
P.new                    ArgumentError: missing keywords: :x, :y
P.new(x: 1, y: 2, z: 3)  ArgumentError: unknown keyword: :z
P.new(1, y: 2)           ArgumentError: wrong number of arguments (given 2, expected 0)
P.new(x: 1)              ArgumentError: missing keyword: :y
P.new(x: 1, y: 2)        #<data P x=1, y=2>
P.new(1, 2)              #<data P x=1, y=2>
P.new(1, 2, 3)           ArgumentError: wrong number of arguments (given 3, expected 0..2)
P = Data.define(:x, :y, :w)
P.new(x: 1, z: 2)        ArgumentError: missing keywords: :y, :w   <-- MISSING first
P.new(z: 2)              ArgumentError: missing keywords: :x, :y, :w
P.new(x:1,y:2,w:3,q:4)   ArgumentError: unknown keywords: :q
```

Rules (empirical): positional arguments fill members left to right; a missing
member list is checked BEFORE an unknown keyword list; `wrong number of
arguments` uses `given <argc>` (the keyword hash counts as one argument) and
`expected 0` when positional arguments sit beside a keyword list, else
`expected 0..<members>`; an empty Data (`Data.define()`) answers `expected 0`.

`Struct` is NOT the same shape (probed): `S = Struct.new(:x, :y)` accepts
`S.new(x: 1, y: 2)` but `S.new(1, y: 2)` is `#<struct S x=1, y={y: 2}>` (the
keyword hash becomes a POSITIONAL value), `S.new(x: 1)` leaves y nil, and
`S.new(1,2,3)` is `struct size differs`. The existing Struct keyword_init arm
and the short-ctor arm already model the shapes the emitter supports; this rung
leaves Struct alone.

## Result

The static raise is emitted only when every argument is a pure read (Ruby
evaluates the arguments before raising; an impure one keeps today's refusal).
Escapes, a `**h` splat, a non-Symbol key, a duplicate key and a program-defined
`self.new` in the chain keep the ordinary path.

See the phase entry in `docs/internals/crystal-backend.md` for the manifest
delta and the run counts.
