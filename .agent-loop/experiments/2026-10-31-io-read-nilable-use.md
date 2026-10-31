# Iteration 379: a local bound from IO#read asserts at a nil-unsafe use (+1 BUILDFAIL→PASS)

## Hypothesis

`data = r.read(100)` is Crystal's `String?` while Ruby answers a String (nil only
at EOF). `data.length` then shipped `undefined method 'size' for Nil`. Ruby raises
NoMethodError at exactly that use when the read DID hit EOF, so an asserting
receiver read is the faithful translation — the same rule the `pop`/`shift` rung
already uses.

## Experiment

The declaration wedge now registers a local bound from `IO#read` in
`nilable_locals` **only when a later read is not nil-safe** (`cr_all_reads_nil_safe`
is the existing tally), so a program that just prints or nil-checks the value
keeps the plain binding. The receiver read then asserts (`.not_nil!`), which is
Ruby's NoMethodError at that use.

## Result

`test/io_nul_bytes.rb` builds and is byte-identical to CRuby (the NUL-containing
pipe read, `data.length`, `data.bytes`, `data[5].ord`, and the File round trip).
Manifest delta is two programs: `test_io_nul_bytes` BUILDFAIL→**PASS** and
`test_string_embedded_nul_core`, which stays PASS. No regression, no new DIFF.

Also probed and reverted in this iteration: relaxing the iteration-378 Hash
pair-find arm so `find`/`detect` emit regardless of the non-empty fact. It gained
nothing (`test_hash_nil_block_body` still refuses, now on `__enum_min_by__0`,
whose receiver is not proven non-empty) and made `test_hash_solo_block_pair`
build but fail on a solo-parameter pair (`-(pair[1])`), so the arm stays as
landed at 378.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A nil-unsafe use of an `IO#read` result asserts like Ruby does; a nil-safe one
keeps the plain binding.

Expected at HEAD: PASS 1,262, DIFF 66, BUILDFAIL 291, REFUSED 6,318.
