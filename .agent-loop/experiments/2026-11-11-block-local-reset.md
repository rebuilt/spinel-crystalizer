# A block-local (`|x; sum|`) is declared nil at the top of the Crystal block

Item: `block_local_shadow` (baseline BUILDFAIL). Third of the three fresh
singletons the handoff named — `test_bundle_file_a` (multi-seam: `binwrite` plus
`Errno::EISDIR` class naming), `flock_nonblock_held` (multi-seam: `File::LOCK_*`
constants, `flock`'s 0/false answer, boxed receiver, `SystemCallError`) and
`comparator_block_arity` (Ruby's key-block arity for sort/min/max plus an Int32
comparator and CRuby's qsort order) were each measured and parked.

## Hypothesis

Ruby's `|x; sum|` declares a block-local that is a FRESH slot, reset to nil on
every invocation, never leaking out. The analyzer already renames a colliding
name (`sum` → `sum__bp7`) and rewrites the block's comma-joined `locals` string
in lock-step (`rename_shadowing_block_locals`). The C backend nils every
non-parameter entry of that string at the top of the body
(`emit_block_locals_reset`, codegen_util.c:2268). The Crystal emitter has no
such reset, so the emitted body reads a name Crystal never declared:

    total__bp24 = (total__bp24 || 0_i64) + x
    Error: can't use variable name 'total__bp24' inside assignment to
           variable 'total__bp24'

## Commands

```sh
bin/spinel --target crystal test/block_local_shadow.rb -S > /tmp/exp/sing/block_local_shadow.cr
crystal build --no-debug -o /tmp/exp/sing/block_local_shadow.bin /tmp/exp/sing/block_local_shadow.cr
# -> Error: can't use variable name 'total__bp24' inside assignment to variable 'total__bp24'
```

Probe of the intended spelling:

```crystal
total = 42_i64
[1_i64, 2_i64, 3_i64].each() do |x|
  total__bp24 = nil
  total__bp24 = (total__bp24 || 0_i64) + x
end
p(total)     # 42
```

## Conclusion

Confirmed: `x = nil` at the top of the block declares the slot, gives Ruby's
per-invocation nil reset, and the later concrete assignment widens the slot to
`Int64 | Nil` without disturbing the enclosing `total`.

Implement the Crystal counterpart in `cr_emit_block`: for each name in the
block's `locals` string that is not one of the block's parameters, emit
`<name> = nil` after the parameter bindings and before the body.

Risk to watch (targeted subset of the 48 corpus programs that declare a
block-local): a block-local read as a concrete receiver after the reset would
now build-fail with "undefined method for Nil". The reset is Ruby's semantics, so
a program that reads it before writing is a genuine nil receiver; measure the
subset for PASS regressions before landing.
