# A method-tail class value renders Ruby's name

Iteration 622 (2026-11-04), M3 item: the DIFF row
`test_root_constant_shadowed_by_module` (family `class-display-name`), whose
whole diff was two rendered class values.

## Hypothesis

`test_root_constant_shadowed_by_module` compares a module-shadowed builtin
constant used as a value and a class value returned from a method:

```
module B
  Hash = 2
  def self.h = ::Hash.new.class
end
class C
  Integer = "i"
  def j = ::Integer
end
p B.h        # Ruby: Hash        got: Hash(SpValue, SpValue)
p C.new.j    # Ruby: Integer     got: Int
```

Both are already modelled elsewhere: an array element / hash value class
constant becomes `SpClassName.new("Name")` (Ruby's name), and `.class` inside
`p`/`puts`/`name`/`to_s` uses the name shim. The missing link is the method
TAIL: a value returned from a method is the caller's value, so it needs the
same Ruby-name spelling.

## Commands and probes

```
bin/spinel --target crystal test/root_constant_shadowed_by_module.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/root_constant_shadowed_by_module.rb > ref.out; diff -u ref.out got.out
```

The two lines above; everything else already agreed.

## Change

1. In the `ConstantReadNode` arm, the `store_elem` condition also accepts a
   value that is the tail of a `DefNode` body (`def j = ::Integer`).
2. In the `.class` render decision, a `.class` that is a method tail also
   renders — gated to CONTAINER receivers (`Hash`/`Array`). A user object's
   `.class` tail is a usable class value (callers may call `.new` on it), so
   shimming it would trade a working value for a build error; measured: an
   ungated version exposed two REFUSED programs as BUILDFAIL and turned
   `test_random_rand_argument` into a different build error.

## A measured dead end (reverted)

A separate experiment asserted `.not_nil!` on a receiver that is a read from a
MIXED array literal (`cr_mixed_literal_elem`), to make
`box[1]["k"]?` (`test_nil_hash_param_boxed_as_nil`) compile. It built, but the
program then raised KeyError on a user method tail doing `@headers[k]` (a
Hash#[] miss is nil in Ruby, raises in Crystal) — no PASS gain, one new DIFF
row, so it was reverted.

## Result

The target is byte-identical to CRuby. Manifest delta is exactly that program
(HASH-only); the one-program corpus run is PASS (was DIFF), **0 regressions**.
Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Expected at HEAD
**PASS 1,538 / DIFF 38 / BUILDFAIL 305**; the inventory row stays until the next
full-run adoption removes it.
