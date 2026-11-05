# A user `hash` reader and `eql?` keyed Hash

Iteration 641 (2026-11-04), M3 item: the BUILDFAIL row `hash_reader_as_key`
(a class whose `hash` is a reader and whose `eql?` drives Hash keys).

## Hypothesis

Two Crystal-vs-Ruby differences:

- Crystal's Hash calls the key's 0-argument `hash` and requires an Integer;
  the program's `attr_reader :hash` over `@hash = nil` makes the reader
  `Int64?`, so `{N.new(nil) => 1}` failed to build for every key type. Ruby
  raises TypeError ("no implicit conversion of nil into Integer"), which the
  test rescues.
- Ruby's Hash compares keys with `eql?`; Crystal's compares with `==`. A class
  that defines `eql?` and leaves `==` at Object's identity (R) had
  structurally-equal keys looking distinct.

## Commands and probes

```
bin/spinel --target crystal test/hash_reader_as_key.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/hash_reader_as_key.rb > ref.out; diff -u ref.out got.out
```

Ruby's answers: `:b`, `nil`, `2`, `true`, `"TypeError"`, `1`.

## Change

- A generated reader named `hash` whose ivar is in the emitter's
  `nilable_ivars` set now answers through a guard that raises Ruby's TypeError
  on nil (and a gated `class TypeError` is emitted).
- A class that defines `eql?` and no `==` gets a synthesized
  `def ==(other); eql?(other); end`, so Crystal's Hash (and `==`) follow the
  key protocol Ruby's Hash uses.

## Result

The target is byte-identical to CRuby. Manifest delta is 2 programs
(`test_optional_ivar_equality_hold` keeps its PASS); the targeted run moves the
target **BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Expected at HEAD **PASS 1,553 / DIFF 37 /
BUILDFAIL 292**.
