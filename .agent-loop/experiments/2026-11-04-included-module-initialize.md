# An included module's `initialize` is not shadowed by the nil seed (1 BUILDFAIL→PASS)

Date: 2026-11-04 (iteration 660)
Item: `STATE.md` frontier (11), the BUILDFAIL frontier — the buildfail survey's
singleton `wrong number of arguments for 'Sp_Box.new'` (`test_dynamic_new_skips_modules`).

## First measurement

```sh
bin/spinel --target crystal test/dynamic_new_skips_modules.rb -S > p.cr
crystal build --release -o p.bin p.cr
# Error: wrong number of arguments for 'Sp_Box.new' (given 1, expected 0)
```

`class Box; include Sized; end` where `Sized` defines `initialize(n)`, and the
program calls `Box.new(3)` through a class VALUE (`[Box].map { |c| c.new(3).n }`,
emitted as Crystal's metaclass array). The emitted class carried a synthesized
`def initialize; @n = nil; end` (the nil seed the emitter adds for a class with
ivars but no `initialize` of its own), which SHADOWED the mixin's constructor —
so `.new(3)` had no 3-argument overload.

## Change

`cr_class_include_init` walks the class's `included_mods`/`prepended_mods`
(transitively) and answers whether a user module defines `initialize`;
`synth_init` now requires `!cr_class_include_init(...)`. The module's own
`initialize` is already emitted inside the included module, and Crystal's mixin
supplies it to the class (the ivar stays declared `T?`, which the mixing-in
`initialize` assigns).

## Validation

* `test_dynamic_new_skips_modules` is byte-identical to CRuby (`[0, 7]`, `[7]`,
  `0`, `7`, `[7]`, `7`, `7`, `[3]`).
* Manifest delta is exactly one program (the target), so nothing else in 9,159
  can move; a 190-program include/inheritance-named subset reports exactly
  `test_dynamic_new_skips_modules: BUILDFAIL → PASS` and **0 regressions**.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,571 expected / DIFF 32 expected / BUILDFAIL 282
expected / REFUSED 7,271**.

## Measured/rejected on the way

Two dead ends recorded so they are not retried:

* `Array#fetch_values` with **no** indexes on a concrete array: implemented,
  but the corpus's only such sites are `yield.fetch_values` receivers whose
  analyzer type is the block-return union, so the arm never fired (manifest
  unchanged) and the program (`test_yield_receiver_builtin_array_hash_string_more_shared`)
  needs the parked per-kind dispatch for 16 methods. Reverted.
* `test_value_leaves_logic`'s `q << "s"` needs the analyzer's array-widening
  walk to follow `&&`/`||` operands (an analysis-hoisting rung), not an emitter
  arm.
